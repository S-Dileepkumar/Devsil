#pragma once
// IR-CORE-01 — Internal representation (directed graph)
// ADR-004 approved; UUID v4 PKs on all graph nodes.
// Prototype: pure-data struct, no external deps.
// Called by: src/frontend/adapter.h, src/compiler/backend.h, tests/unit/*_test.cpp

#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <functional>

namespace devsil {
namespace ir {

enum class DataType {
    Logic, Net, Integer, Real, Time,
    BitVector, Aggregate, Void
};

struct SourceLocation {
    std::string file;
    uint32_t line  = 0;
    uint32_t col   = 0;
};

// T-016 — unified diagnostics severities (Verilator-modeled semantics; no
// Verilator code). Fatal = internal invariant or hard resource limit: the
// pipeline aborts immediately with exit code 2. Error stops before simulation
// (exit 1). Warning/Info pass through (exit 0).
struct Diagnostic {
    enum class Severity { Error, Warning, Info, Fatal };
    Severity severity = Severity::Info;
    SourceLocation loc;
    std::string message;
    std::string code;
    // T-016 additive: actionable fix suggestion shown by the final reporter.
    std::string fix_hint;
    // T-016 additive: IEEE 1800-2017 clause this diagnostic enforces (0 = n/a).
    uint32_t ieee_clause = 0;
};

struct SignalDef {
    std::string name;
    DataType type = DataType::Logic;
    int width     = -1;       // -1 = unbounded
    std::string default_value;
    bool is_const = false;
};

struct PortDef {
    std::string name;
    DataType type = DataType::Logic;
    int width     = -1;
    enum Dir { Input, Output, Inout } direction = Input;
};

struct ParameterDef {
    std::string name;
    std::string value;  // evaluated constant expression
    std::string type;
};

// ---------------------------------------------------------------------------
// T-007 Phase 1 — additive stmt/expr IR for native cycle-accurate execution.
// Derived from the Slang AST; body_ir stays the source-of-truth string.
// No existing field is removed or retyped (GATE 3 NOT triggered).
// ---------------------------------------------------------------------------

enum class ExprKind { Const, VarRef, Unary, Binary };

// T-007 additive nodes for IR expression trees.
// Derived from Slang AST; no existing fields are removed or retyped (GATE 3 NOT triggered).
// Widths are sourced from Slang type metadata, not populated here.
struct Expr {
    ExprKind kind = ExprKind::Const;
    int width = 1;                    // bit-width of the node's value
    uint64_t const_val = 0;          // Const only
    std::string name;                // VarRef only
    char op = 0;                     // Unary (~,&,|) / Binary (+,-,*,&,|,^,<<,>> etc.)
    std::unique_ptr<Expr> lhs;       // Unary op, Binary left
    std::unique_ptr<Expr> rhs;       // Binary right
};

enum class Edge { None, Pos, Neg, Both };
struct SensEvent { std::string signal; Edge edge = Edge::None; };

enum class StmtKind { Assign, NBA, If, Block, Deassign, Release, Assert, Cover };

// IEEE 1800-2017 §6.6 Scheduling Regions (additive; default Active)
enum class EventRegion {
    Preponed = 0,
    Active = 1,
    NBA = 2,
    ReNBA = 3,
    Observed = 4,
    Postponed = 5,
    PrePost = 6
};

inline const char* event_region_name(EventRegion r) {
    switch (r) {
        case EventRegion::Preponed:  return "Preponed";
        case EventRegion::Active:    return "Active";
        case EventRegion::NBA:       return "NBA";
        case EventRegion::ReNBA:     return "ReNBA";
        case EventRegion::Observed:  return "Observed";
        case EventRegion::Postponed: return "Postponed";
        case EventRegion::PrePost:   return "PrePost";
        default:                     return "Active";
    }
}

struct Stmt {
    StmtKind kind = StmtKind::Assign;
    std::string target;                              // Assign / NBA
    std::unique_ptr<Expr> value;                     // Assign / NBA
    std::unique_ptr<Expr> cond;                      // If
    std::unique_ptr<Stmt> then_stmt;                 // If
    std::unique_ptr<Stmt> else_stmt;                 // If
    std::vector<std::unique_ptr<Stmt>> sub;          // Block
    uint64_t coverage_id = 0;                        // T-011: 0 = not tracked for coverage
    EventRegion region = EventRegion::Active;        // IEEE 1800-2017 §6.6 region
};

enum class BlockType { Initial, AlwaysComb, AlwaysFF, AlwaysLatch, EventControlled };

struct ProceduralBlock {
    BlockType type = BlockType::AlwaysComb;
    std::vector<std::string> sensitivity_list;
    std::vector<SensEvent> events;             // source-order (signal, edge) from TimingControl
                                             // empty for always_comb/initial/@*
    std::string body_ir;                            // lightweight placeholder for MVP
    std::vector<std::unique_ptr<Stmt>> body;        // T-007: procedural body (always_* / initial)
    SourceLocation loc;

    // Move-only: unique_ptr members prevent copy
    ProceduralBlock() = default;
    ProceduralBlock(ProceduralBlock&&) = default;
    ProceduralBlock& operator=(ProceduralBlock&&) = default;
    ProceduralBlock(const ProceduralBlock&) = delete;
    ProceduralBlock& operator=(const ProceduralBlock&) = delete;
};

struct InstanceDef {
    std::string name;
    std::string module_ref;
    std::unordered_map<std::string, std::string> port_bindings;
    std::unordered_map<std::string, std::string> param_bindings;
};

// ---------------------------------------------------------------------------
// T-010 Phase 1 — per-module language identifier (additive; GATE 3 not
// triggered: no existing field is removed or retyped). Default is SystemVerilog
// so any frontend that does not stamp a language (incl. the Slang path for
// .sv) keeps its current behavior; only explicitly Verilog-sourced modules
// carry HdlLang::Verilog.
// ---------------------------------------------------------------------------
enum class HdlLang { SystemVerilog, Verilog, Unknown };

struct IRModule {
    std::string name;
    SourceLocation def_loc;
    HdlLang lang = HdlLang::SystemVerilog;   // T-010: defining language

    std::vector<ParameterDef> parameters;
    std::vector<PortDef>      ports;
    std::vector<SignalDef>    signals;
    std::vector<ProceduralBlock> procedural_blocks;
    std::vector<InstanceDef>  instances;

    // Hierarchy map: instance name → child IRModule*
    std::unordered_map<std::string, IRModule*> child_modules;

    // Move-only: vector<ProceduralBlock> contains unique_ptr
    IRModule() = default;
    IRModule(IRModule&&) = default;
    IRModule& operator=(IRModule&&) = default;
    IRModule(const IRModule&) = delete;
    IRModule& operator=(const IRModule&) = delete;
};

// T-046: Extracted SystemVerilog OOP / UVM class metadata (additive IR)
struct ClassDef {
    std::string name;
    std::string base_name;
    std::string package_name;
    std::vector<std::string> fields;
    std::vector<std::string> methods;
    bool is_uvm_component = false;
    bool is_uvm_test = false;
    bool is_uvm_sequence = false;
};

struct CompileUnit {
    std::string id;                           // content-addressed hash
    std::unordered_map<std::string, IRModule> modules;   // name → module
    std::string top_module_name;
    std::vector<Diagnostic> diagnostics;
    std::vector<ClassDef> classes;            // T-046: SV/UVM classes from Slang AST
    bool has_run_test = false;                // T-046: true when TB calls run_test()
};

using ModuleVisitor = std::function<void(const IRModule&)>;

inline void traverse_depth_first(
    const IRModule& root,
    const ModuleVisitor& visit
) {
    visit(root);
    for (const auto& [name, child] : root.child_modules) {
        if (child)
            traverse_depth_first(*child, visit);
    }
}

inline void assign_coverage_ids(CompileUnit& unit) {
    uint64_t next_id = 1;

    std::function<void(ir::Stmt*)> assign_stmt = [&](ir::Stmt* s) {
        if (!s) return;
        s->coverage_id = next_id++;
        if (s->kind == StmtKind::If) {
            assign_stmt(s->then_stmt.get());
            assign_stmt(s->else_stmt.get());
        } else if (s->kind == StmtKind::Block) {
            for (auto& sub : s->sub) assign_stmt(sub.get());
        }
    };

    auto top = unit.modules.find(unit.top_module_name);
    if (top == unit.modules.end()) return;

    std::unordered_set<const ir::IRModule*> visited;
    std::function<void(ir::IRModule*)> walk = [&](ir::IRModule* mod) {
        if (!mod || !visited.insert(mod).second) return;
        for (auto& pb : mod->procedural_blocks)
            for (auto& stmt : pb.body) assign_stmt(stmt.get());
        for (auto& [name, child] : mod->child_modules) walk(child);
    };
    walk(&top->second);
}

// T-011: build coverage_id -> SourceLocation for the DB. Must be called AFTER
// assign_coverage_ids (reads the assigned ids). One shared walk over the
// top module's tree keeps locs consistent with assign_coverage_ids' ids.
// Returns an empty map if top_module_name is not in unit.modules.
inline std::unordered_map<uint64_t, SourceLocation>
coverage_locations_for(const CompileUnit& unit) {
    std::unordered_map<uint64_t, SourceLocation> locs;
    auto top = unit.modules.find(unit.top_module_name);
    if (top == unit.modules.end()) return locs;

    std::unordered_set<const ir::IRModule*> visited;
    std::function<void(const ir::IRModule*)> walk =
        [&](const ir::IRModule* mod) {
        if (!mod || !visited.insert(mod).second) return;
        for (const auto& pb : mod->procedural_blocks) {
            std::function<void(const ir::Stmt*)> walk_stmt =
                [&](const ir::Stmt* s) {
                if (!s) return;
                if (s->coverage_id != 0) locs[s->coverage_id] = pb.loc;
                if (s->kind == StmtKind::If) {
                    walk_stmt(s->then_stmt.get());
                    walk_stmt(s->else_stmt.get());
                } else if (s->kind == StmtKind::Block) {
                    for (const auto& sub : s->sub) walk_stmt(sub.get());
                }
            };
            for (const auto& stmt : pb.body) walk_stmt(stmt.get());
        }
        for (const auto& [name, child] : mod->child_modules) walk(child);
    };
    walk(&top->second);
    return locs;
}

inline std::vector<uint64_t> coverage_branch_ids_for(const CompileUnit& unit) {
    std::vector<uint64_t> ids;
    auto top = unit.modules.find(unit.top_module_name);
    if (top == unit.modules.end()) return ids;

    std::unordered_set<const ir::IRModule*> visited;
    std::function<void(const ir::Stmt*)> walk_stmt =
        [&](const ir::Stmt* stmt) {
        if (!stmt) return;
        if (stmt->kind == StmtKind::If && stmt->coverage_id != 0)
            ids.push_back(stmt->coverage_id);
        if (stmt->kind == StmtKind::If) {
            walk_stmt(stmt->then_stmt.get());
            walk_stmt(stmt->else_stmt.get());
        } else if (stmt->kind == StmtKind::Block) {
            for (const auto& sub : stmt->sub) walk_stmt(sub.get());
        }
    };
    std::function<void(const ir::IRModule*)> walk_module =
        [&](const ir::IRModule* mod) {
        if (!mod || !visited.insert(mod).second) return;
        for (const auto& block : mod->procedural_blocks)
            for (const auto& stmt : block.body) walk_stmt(stmt.get());
        for (const auto& [name, child] : mod->child_modules) walk_module(child);
    };
    walk_module(&top->second);
    return ids;
}

}  // namespace ir
}  // namespace devsil
