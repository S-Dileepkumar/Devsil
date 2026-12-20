//------------------------------------------------------------------------------
// dependency_analyzer.h
// T-008 Smart Rebuilds - Dependency Analyzer (header-only, C++20)
//
// Traverses the Slang AST to build a module dependency DAG and a deterministic
// cache key that incorporates hierarchical instance references and parameter
// overrides (ParamVal / HierarchyOverrideNode).
//
// Cache key = SHA-256 hash hex string (64 chars) as per MISSION_T-008 spec.
// Style: Allman braces, 4-space indent, 100-column limit, RAII, no raw new/delete.
//------------------------------------------------------------------------------
#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include "sha256_utils.h"

// Slang includes required for AST traversal.
// Gate: only compiled when DEV_SIL_SMART_REBUILDS is defined.
#ifndef DEV_SIL_SMART_REBUILDS
#error "dependency_analyzer.h requires DEV_SIL_SMART_REBUILDS to be defined"
#endif

#include "slang/ast/Compilation.h"
#include "slang/ast/symbols/CompilationUnitSymbols.h"
#include "slang/ast/symbols/InstanceSymbols.h"
#include "slang/ast/symbols/ParameterSymbols.h"
#include "slang/ast/Symbol.h"

namespace devsil::compiler
{

/// A single node in the module dependency graph.
/// Dependencies are sorted alphabetically so that the cache key is stable.
struct DepDAG
{
    std::string module_name;
    std::vector<std::string> dependencies;
    std::string cache_key;  // SHA-256 hex string (64 chars)
};

namespace detail
{

/// Recursively collect module names referenced by the instance hierarchy.
/// Walks InstanceBodySymbol::members() (Slang AST traversal).
inline void collect_instance_deps(const slang::ast::InstanceBodySymbol& body,
                                  std::set<std::string>& deps,
                                  std::unordered_set<const void*>& visited)
{
    if (!visited.insert(static_cast<const void*>(&body)).second)
    {
        return;
    }

    for (const auto& member : body.members())
    {
        if (member.kind == slang::ast::SymbolKind::Instance)
        {
            const auto& inst = member.as<slang::ast::InstanceSymbol>();
            const auto& def = inst.getDefinition();
            deps.emplace(std::string(def.name));
            collect_instance_deps(inst.body, deps, visited);
        }
        else if (member.kind == slang::ast::SymbolKind::InstanceArray)
        {
            const auto& arr = member.as<slang::ast::InstanceArraySymbol>();
            for (const auto* elem : arr.elements)
            {
                if (elem && elem->kind == slang::ast::SymbolKind::Instance)
                {
                    const auto& inst = elem->as<slang::ast::InstanceSymbol>();
                    const auto& def = inst.getDefinition();
                    deps.emplace(std::string(def.name));
                    collect_instance_deps(inst.body, deps, visited);
                }
            }
        }
    }
}

/// Fold parameter values and overrides into cache key material.
/// An overridden parameter (ParamVal) changes elaborated body and invalidates cache.
inline void hash_parameters(const slang::ast::InstanceBodySymbol& body,
                            std::string& key_material)
{
    for (const auto* param : body.getParameters())
    {
        if (!param)
        {
            continue;
        }

        // ParameterSymbolBase wraps a Symbol; access name and kind via the wrapped symbol.
        key_material += std::string(param->symbol.name);

        if (param->symbol.kind == slang::ast::SymbolKind::Parameter)
        {
            const auto* valueParam = &param->symbol.as<slang::ast::ParameterSymbol>();
            if (valueParam->isOverridden())
            {
                key_material += "param_override";
            }

            const auto& cv = valueParam->getValue();
            if (!cv.bad())
            {
                key_material += cv.toString();
            }
        }
        else
        {
            key_material += "type_param";
        }
    }
}

/// Locate an InstanceSymbol whose definition matches the requested module name.
inline const slang::ast::InstanceSymbol* find_instance(
    slang::ast::Compilation& compilation,
    std::string_view module_name)
{
    auto& root = compilation.getRoot();

    // Prefer top-level match.
    for (const auto* top : root.topInstances)
    {
        if (top && top->getDefinition().name == module_name)
        {
            return top;
        }
    }

    // Fallback: depth-first search.
    std::function<const slang::ast::InstanceSymbol*(
        const slang::ast::InstanceBodySymbol&)> search =
        [&](const slang::ast::InstanceBodySymbol& body)
        -> const slang::ast::InstanceSymbol*
    {
        for (const auto& member : body.members())
        {
            if (member.kind == slang::ast::SymbolKind::Instance)
            {
                const auto& inst = member.as<slang::ast::InstanceSymbol>();
                if (inst.getDefinition().name == module_name)
                {
                    return &inst;
                }
                if (const auto* found = search(inst.body))
                {
                    return found;
                }
            }
        }
        return nullptr;
    };

    for (const auto* top : root.topInstances)
    {
        if (top)
        {
            if (const auto* found = search(top->body))
            {
                return found;
            }
        }
    }
    return nullptr;
}

} // namespace detail

/// Build a dependency DAG for the supplied module names.
///
/// Algorithm:
///   1. Locate InstanceSymbol(s) matching each requested module name.
///   2. Traverse InstanceBodySymbol members (instance → module edges).
///   3. Collect nested module names; sort alphabetically.
///   4. Fold parameter overrides (ParamVal) into SHA-256 cache key.
///
/// When several module_names are given, the first becomes the primary
/// module_name of the returned DepDAG; all contribute dependencies and key material.
[[nodiscard]] inline DepDAG build_dependency_dag(
    slang::ast::Compilation& compilation,
    const std::vector<std::string>& module_names)
{
    DepDAG dag;
    if (module_names.empty())
    {
        return dag;
    }

    dag.module_name = module_names.front();

    std::set<std::string> dep_set;
    std::unordered_set<const void*> visited;
    std::string key_material = dag.module_name;
    bool primary_found = false;

    for (const auto& name : module_names)
    {
        const auto* inst = detail::find_instance(compilation, name);
        if (!inst)
        {
            // Record missing module so caller can detect it.
            dep_set.insert(name);
            key_material += name;
            continue;
        }
        if (name == dag.module_name)
        {
            primary_found = true;
        }

        detail::collect_instance_deps(inst->body, dep_set, visited);
        key_material += inst->getDefinition().name;
        detail::hash_parameters(inst->body, key_material);
    }

    // A found module is never its own dependency; a missing module's record
    // (inserted above) must survive so the caller can detect it.
    if (primary_found)
    {
        dep_set.erase(dag.module_name);
    }

    // Set is ordered; explicit sort documents deterministic-key contract.
    dag.dependencies.assign(dep_set.begin(), dep_set.end());
    std::sort(dag.dependencies.begin(), dag.dependencies.end());

    for (const auto& d : dag.dependencies)
    {
        key_material += d;
    }

    dag.cache_key = sha256_detail::hex(key_material);
    return dag;
}

} // namespace devsil::compiler