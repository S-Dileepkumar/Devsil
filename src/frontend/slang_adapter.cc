#include "../frontend/adapter.h"
#include "slang/driver/Driver.h"
#include "slang/ast/Compilation.h"
#include "slang/ast/Symbol.h"
#include "slang/ast/SemanticFacts.h"
#include "slang/ast/symbols/MemberSymbols.h"
#include "slang/ast/Statement.h"
#include "slang/ast/Expression.h"
#include "slang/ast/types/AllTypes.h"
#include "slang/ast/symbols/ClassSymbols.h"
#include "slang/ast/symbols/BlockSymbols.h"
#include "slang/ast/symbols/CompilationUnitSymbols.h"
#include "slang/ast/symbols/InstanceSymbols.h"
#include "slang/ast/symbols/ParameterSymbols.h"
#include "slang/ast/symbols/PortSymbols.h"
#include "slang/ast/statements/MiscStatements.h"
#include "slang/ast/statements/ConditionalStatements.h"
#include "slang/ast/statements/LoopStatements.h"
#include "slang/ast/expressions/AssignmentExpressions.h"
#include "slang/ast/expressions/OperatorExpressions.h"
#include "slang/ast/expressions/MiscExpressions.h"
#include "slang/ast/expressions/LiteralExpressions.h"
#include "slang/ast/expressions/ConversionExpression.h"
#include "slang/ast/expressions/Operator.h"
#include "slang/ast/symbols/ValueSymbol.h"
#include "slang/numeric/SVInt.h"
#include "slang/syntax/AllSyntax.h"
#include "slang/analysis/AnalysisManager.h"
#include "slang/analysis/AnalysisOptions.h"
#include "slang/analysis/DFAResults.h"
#include "slang/ast/TimingControl.h"
#include "../core/diagnostics.h"
#include <string>
#include <memory>

namespace devsil {
namespace frontend {

// PURPOSE: Translate Slang AST into IR fields (params, ports, instances, blocks).
// CALLERS: src/main.cpp via create_adapter(); tests/unit/frontend_test.cpp.

class SlangAdapter : public ISlangAdapter {
public:
    std::string get_version() const override { return "slang-real"; }

    slang::ast::Compilation* get_compilation() override { return compilation_.get(); }

    ir::CompileUnit parse(const std::vector<std::string>& source_files,
                          const std::vector<std::string>& include_paths,
                          const std::vector<std::string>& defines) override {
        ir::CompileUnit unit;
        unit.id = "slang-compiled";

        // T-008: Store Driver alongside Compilation to keep SourceManager
        // alive. Driver owns SourceManager which owns FileData containing
        // string storage referenced by Compilation symbols. Must store both
        // to prevent heap-use-after-free when accessing Compilation after parse().
        auto driver = std::make_unique<slang::driver::Driver>();
        driver->addStandardArgs();

        std::string argstr;
        for (const auto& file : source_files) {
            if (!argstr.empty()) argstr += ' ';
            argstr += file;
        }
        for (const auto& path : include_paths) argstr += " -I" + path;
        for (const auto& def : defines) {
            if (!def.empty() && (def[0] == '-' || def[0] == '+')) {
                argstr += ' ' + def;
            } else {
                argstr += " -D" + def;
            }
        }

        slang::CommandLine::ParseOptions po;
        po.ignoreProgramName = true;
        if (!driver->parseCommandLine(argstr, po)) return unit;
        if (!driver->processOptions()) return unit;
        if (!driver->parseAllSources()) return unit;
        auto compilation = driver->createCompilation();
        if (!compilation) return unit;

        const bool compiled_ok = driver->runFullCompilation();

        // T-008: Store driver first (keeps SourceManager alive for string storage),
        // then move compilation into unique_ptr for dependency analysis.
        driver_ = std::move(driver);
        compilation_ = std::move(compilation);

        // T-016: map Slang diagnostics into the unified funnel (even when
        // compilation fails, so errors flow through DiagnosticSink).
        {
            ir::DiagnosticSink sink{&unit.diagnostics};
            map_slang_diagnostics(*driver_, sink);
        }

        if (!compiled_ok) return unit;

        // Freeze compilation before analysis (required for slanged analysis)
        compilation_->freeze();

        // Run analysis to extract sensitivity lists for procedural blocks
        slang::analysis::AnalysisManager analysisManager;
        analysisManager.analyze(*compilation_);

        auto& root = compilation_->getRoot();
        std::unordered_map<std::string, bool> done;

        // Get analyzed scope for top instance bodies
        // Note: getCanonicalBody() may return a different pointer than body, so use that for analysis lookup
        const slang::analysis::AnalyzedScope* analyzedScope = nullptr;
        if (root.topInstances.size() == 1 && root.topInstances[0]) {
            auto* instanceBody = root.topInstances[0];
            // Use canonical body if available (for parameterized instances)
            auto* canonicalBody = instanceBody->getCanonicalBody();
            auto* bodyToAnalyze = canonicalBody ? canonicalBody : &instanceBody->body;
            analyzedScope = analysisManager.getAnalyzedScope(*bodyToAnalyze);
        }

        for (auto top : root.topInstances)
            if (top) extractModule(*top, unit, done, nullptr, analyzedScope);

        // Definitions never instantiated: bare entry (shortcut: params only,
        // no instance body to elaborate; upgrade when unconnected ports needed).
        for (auto cu : root.compilationUnits) {
            for (auto& sym : cu->members()) {
                if (sym.kind != slang::ast::SymbolKind::Definition) continue;
                auto name = std::string(sym.name);
                if (done[name]) continue;
                done[name] = true;
                ir::IRModule mod;
                mod.name = name;
                mod.lang = detectLang(sym.as<slang::ast::DefinitionSymbol>());  // T-010
                extractParameters(sym.as<slang::ast::DefinitionSymbol>(), mod);
                unit.modules[name] = std::move(mod);
            }
        }

        // Determine top module name:
        // 1. If exactly one top instance exists, use it.
        // 2. Else if there's only one module, use that.
        // 3. Else pick the first module (deterministic fallback).
        if (root.topInstances.size() == 1 && root.topInstances[0]) {
            unit.top_module_name = std::string(
                root.topInstances[0]->getDefinition().name);
        } else if (unit.modules.size() == 1) {
            unit.top_module_name = unit.modules.begin()->first;
        } else if (!unit.modules.empty()) {
            unit.top_module_name = unit.modules.begin()->first;
        }

        // T-046: Extract SV OOP / UVM classes and detect run_test() calls from Slang AST
        extractUserClassesAndUvm(root, unit);

        return unit;
    }

private:
    // T-016 — translate Slang diagnostics into ir::Diagnostic entries via the
    // unified sink. Severity mapping: Slang Error/Fatal -> Error (parse-stage
    // fatals are recoverable pipeline stoppers, not tool invariants), Warning
    // -> Warning, Note/Ignored -> Info. Location comes from the SourceManager.
    // The Slang code name is embedded in the message for cross-referencing
    // Slang's own documentation; DevSil's DSV-FRONT code family marks the
    // mapping origin (frontend diagnostics are heterogeneous, so they share
    // one code with the Slang subsystem name in the text).
    void map_slang_diagnostics(slang::driver::Driver& driver,
                               ir::DiagnosticSink& sink) {
        const auto* sm =
            compilation_ ? compilation_->getSourceManager() : nullptr;
        for (const auto& diag : compilation_->getAllDiagnostics()) {
            ir::Diagnostic::Severity sev;
            switch (slang::getDefaultSeverity(diag.code)) {
                case slang::DiagnosticSeverity::Fatal:
                case slang::DiagnosticSeverity::Error:
                    sev = ir::Diagnostic::Severity::Error;
                    break;
                case slang::DiagnosticSeverity::Warning:
                    sev = ir::Diagnostic::Severity::Warning;
                    break;
                default:
                    sev = ir::Diagnostic::Severity::Info;
                    break;
            }

            ir::SourceLocation loc;
            if (sm) {
                loc.file = std::string(sm->getFileName(diag.location));
                loc.line = static_cast<uint32_t>(sm->getLineNumber(diag.location));
                loc.col = static_cast<uint32_t>(
                    sm->getColumnNumber(diag.location));
            }

            // Suppress noisy non-error advisories from vendored third_party/uvm-core/
            // so human and AI debug logs focus on user RTL/TB diagnostics.
            // Errors and Fatals always survive.
            if (sev != ir::Diagnostic::Severity::Error &&
                sev != ir::Diagnostic::Severity::Fatal &&
                loc.file.find("third_party/uvm-core/") != std::string::npos) {
                continue;
            }

            // Use slang's own formatted message (subsystem + code number + text).
            // DevSil maps severity; the full message is kept for provenance.
            std::string msg = driver.diagEngine.formatMessage(diag);

            // DevSil code prefix: FRONT for frontend, runtime code assigned later.
            // Format: <PREFIX>-<NNNN>; user-facing text already contains the
            // subsystem details from slang, so the prefix mainly serves as a
            // grouping in the final report rather than as a raw code lookup.
            // For reference, the diag code subsystem+number pair is:
            std::string code = "DSV-FRONT-" + std::to_string(
                static_cast<uint16_t>(diag.code.getSubsystem()) * 1000 +
                diag.code.getCode());

            sink.emit(sev, code, loc, msg,
                      /*fix_hint=*/"", /*ieee_clause=*/0);
        }
    }

    // T-008: Store driver first (keeps SourceManager alive for string storage).
    // Driver owns SourceManager which owns FileData containing string storage
    // referenced by Compilation symbols. Must outlive compilation_.
    std::unique_ptr<slang::driver::Driver> driver_;

    // T-008: Store compilation for dependency analysis (RAII - owns via unique_ptr)
    std::unique_ptr<slang::ast::Compilation> compilation_;

    // T-046: Extract user SystemVerilog OOP / UVM ClassType symbols from Slang AST
    // into ir::CompileUnit::classes and detect run_test() invocations.
    void extractUserClassesAndUvm(const slang::ast::RootSymbol& root,
                                  ir::CompileUnit& unit) {
        std::unordered_set<std::string> seen;

        auto extract_from_scope = [&](const slang::ast::Scope& scope,
                                      const std::string& pkg_name) {
            for (const auto& sym : scope.members()) {
                if (sym.kind != slang::ast::SymbolKind::ClassType) continue;
                const auto& cls = sym.as<slang::ast::ClassType>();
                const std::string cls_name(cls.name);
                if (cls_name.empty() || !seen.insert(pkg_name + "::" + cls_name).second) {
                    continue;
                }
                ir::ClassDef cd;
                cd.name = cls_name;
                cd.package_name = pkg_name;
                if (const auto* base = cls.getBaseClass()) {
                    if (const auto* bt = base->as_if<slang::ast::ClassType>()) {
                        cd.base_name = std::string(bt->name);
                    }
                }
                // Walk inheritance chain to classify UVM role
                const slang::ast::Type* cur = &cls;
                for (int depth = 0; cur && depth < 16; ++depth) {
                    const auto* ct = cur->as_if<slang::ast::ClassType>();
                    if (!ct) break;
                    const std::string_view n = ct->name;
                    if (n == "uvm_test") cd.is_uvm_test = true;
                    if (n == "uvm_component") cd.is_uvm_component = true;
                    if (n == "uvm_sequence_base" || n == "uvm_sequence") cd.is_uvm_sequence = true;
                    cur = ct->getBaseClass();
                }
                for (const auto& m : cls.members()) {
                    if (m.kind == slang::ast::SymbolKind::ClassProperty) {
                        cd.fields.emplace_back(m.name);
                    } else if (m.kind == slang::ast::SymbolKind::Subroutine) {
                        cd.methods.emplace_back(m.name);
                    }
                }
                unit.classes.push_back(std::move(cd));
            }
        };

        for (const auto* pkg : compilation_->getPackages()) {
            if (!pkg) continue;
            const std::string pname(pkg->name);
            if (pname == "std" || pname == "uvm_pkg") continue;
            extract_from_scope(*pkg, pname);
        }
        for (const auto* cu : root.compilationUnits) {
            if (!cu) continue;
            extract_from_scope(*cu, "");
        }

        // Detect run_test() in top instance source text via Slang syntax tree
        for (const auto* top : root.topInstances) {
            if (!top) continue;
            if (const auto* syntax = top->getDefinition().getSyntax()) {
                if (syntax->toString().find("run_test") != std::string::npos) {
                    unit.has_run_test = true;
                }
            }
        }
    }

    // Recursively fill a module from an instance body and link child_modules.
    // (unordered_map: node pointers stay valid on insert, so IRModule* links
    //  into unit.modules are safe.)
    void extractModule(const slang::ast::InstanceSymbol& inst, ir::CompileUnit& unit,
                       std::unordered_map<std::string, bool>& done,
                       [[maybe_unused]] ir::IRModule* parent,
                       const slang::analysis::AnalyzedScope* analyzedScope) {
        auto& def = inst.getDefinition();
        auto name = std::string(def.name);
        auto& mod = unit.modules[name];
        if (!done[name]) {
            mod.name = name;
            mod.lang = detectLang(def);  // T-010: stamp defining language
            extractParameters(def, mod);
            extractPorts(inst, mod);
            extractSignals(inst.body, mod);
            extractInstances(inst.body, mod);
            extractBlocks(inst.body, mod, analyzedScope);
            done[name] = true;
        }

        for (auto& sym : inst.body.members()) {
            if (sym.kind != slang::ast::SymbolKind::Instance) continue;
            auto& child = sym.as<slang::ast::InstanceSymbol>();
            auto childName = std::string(child.getDefinition().name);
            // Link child module into CURRENT module's child_modules map
            mod.child_modules[std::string(child.name)] =
                &unit.modules[childName];
            // Get analyzed scope for child instance body
            const slang::analysis::AnalyzedScope* childAnalyzedScope = nullptr;
            if (analyzedScope) {
                // Note: for child instances we'd need to find their analyzed scope
                // For MVP, we rely on the top-level analyzed scope
                childAnalyzedScope = analyzedScope;
            }
            extractModule(child, unit, done, &mod, childAnalyzedScope);
        }
    }

    // T-010 Phase 1 — stamp the module's defining language by its source
    // file extension. Slang ingests .v (Verilog-2001/2005) and .sv the same
    // way; the language tag is what separates them in the unified IR. Falls
    // back to SystemVerilog when the source file can't be resolved.
    ir::HdlLang detectLang(const slang::ast::DefinitionSymbol& def) const {
        const auto* sm = compilation_ ? compilation_->getSourceManager() : nullptr;
        if (!sm)
            return ir::HdlLang::SystemVerilog;
        std::string file = std::string(sm->getFileName(def.location));
        std::string ext;
        auto p = file.rfind('.');
        if (p != std::string::npos)
            ext = file.substr(p + 1);
        // shortcut: extension decides; upgrade to a suffix list when VHDL
        // (T-011) adds .vhd/.vhdl to the same tag.
        if (ext == "v" || ext == "vh")
            return ir::HdlLang::Verilog;
        return ir::HdlLang::SystemVerilog;
    }

    // Module parameters (skip port/local params).
    void extractParameters(const slang::ast::DefinitionSymbol& def,
                           ir::IRModule& mod) {
        for (const auto& pd : def.parameters) {
            if (pd.isPortParam || pd.isLocalParam) continue;
            ir::ParameterDef pdef;
            pdef.name = std::string(pd.name);
            mod.parameters.push_back(std::move(pdef));
        }
    }

    // Extract module-internal VariableSymbol / NetSymbol declarations into mod.signals
    // so both LLVM backends and the native engine resolve internal regs/wires.
    void extractSignals(const slang::ast::InstanceBodySymbol& body,
                        ir::IRModule& mod) {
        std::unordered_set<std::string> seen;
        for (const auto& p : mod.ports) seen.insert(p.name);
        for (const auto& s : mod.signals) seen.insert(s.name);

        visitScopeSymbols(body, [&](const slang::ast::Symbol& sym) {
            if (sym.name.empty()) return;
            std::string sig_name(sym.name);
            if (seen.count(sig_name)) return;

            int width = 0;
            ir::DataType sig_type = ir::DataType::Logic;
            bool is_reg = false;
            if (sym.kind == slang::ast::SymbolKind::Variable) {
                const auto& var = sym.as<slang::ast::VariableSymbol>();
                const auto& ty = var.getType();
                if (!ty.isIntegral() && !ty.isFloating()) return;
                width = static_cast<int>(ty.getBitWidth());
                is_reg = true;
                if (ty.isFloating()) sig_type = ir::DataType::Real;
            } else if (sym.kind == slang::ast::SymbolKind::Net) {
                const auto& net = sym.as<slang::ast::NetSymbol>();
                const auto& ty = net.getType();
                if (!ty.isIntegral() && !ty.isFloating()) return;
                width = static_cast<int>(ty.getBitWidth());
                if (ty.isFloating()) sig_type = ir::DataType::Real;
            } else {
                return;
            }

            if (width <= 0) return;
            ir::SignalDef s;
            s.name = sig_name;
            s.type = sig_type;
            s.width = width;
            (void)is_reg;
            seen.insert(sig_name);
            mod.signals.push_back(std::move(s));
        });
    }

    // Port list from the instance body; expands MultiPortSymbol.
    void extractPorts(const slang::ast::InstanceSymbol& inst, ir::IRModule& mod) {
        for (auto portSym : inst.body.getPortList()) {
            if (auto ps = portSym->as_if<slang::ast::PortSymbol>()) {
                const auto& ty = ps->getType();
                if (!ty.isIntegral() && !ty.isFloating()) return;
                addPort(ps->name, ps->direction, ps->getType().getBitWidth(),
                        ty.isFloating() ? ir::DataType::Real : ir::DataType::Logic, mod);
            }
            else if (auto mp = portSym->as_if<slang::ast::MultiPortSymbol>()) {
                for (auto sub : mp->ports) {
                    const auto& ty = sub->getType();
                    if (!ty.isIntegral() && !ty.isFloating()) continue;
                    addPort(sub->name, sub->direction,
                            sub->getType().getBitWidth(),
                            ty.isFloating() ? ir::DataType::Real : ir::DataType::Logic, mod);
                }
            }
        }
    }

    void addPort(const std::string_view name, slang::ast::ArgumentDirection dir,
                 int width, ir::DataType type, ir::IRModule& mod) {
        ir::PortDef pdef;
        pdef.name = std::string(name);
        pdef.direction = dirFromSlang(dir);
        pdef.width = width;
        pdef.type = type;
        mod.ports.push_back(std::move(pdef));
    }

    // Child instantiations inside the body scope.
    void extractInstances(const slang::ast::InstanceBodySymbol& body,
                          ir::IRModule& mod) {
        for (auto& sym : body.members()) {
            if (sym.kind != slang::ast::SymbolKind::Instance) continue;
            auto& inst = sym.as<slang::ast::InstanceSymbol>();

            ir::InstanceDef idef;
            idef.name = std::string(inst.name);
            idef.module_ref = std::string(inst.getDefinition().name);

            for (auto conn : inst.getPortConnections()) {
                if (!conn) continue;
                const auto* expr = conn->getExpression();
                // shortcut: syntax-backed connections keep their source text;
                // lvalue out/inout bindings are lazily bound (no syntax), so
                // peel Conversion wrappers and take the referenced symbol name.
                // Upgrade when binding analysis needs expression semantics.
                std::string bind_text;
                if (expr && expr->syntax) {
                    bind_text = expr->syntax->toString();
                } else {
                    // lvalue out/inout connections are lazily bound: slang wraps
                    // them as an implied-arg assignment; the connected variable
                    // is the LHS. Peel Conversions, then take the symbol name.
                    const auto* cur = expr;
                    while (cur && cur->kind ==
                                   slang::ast::ExpressionKind::Conversion) {
                        cur = &cur->as<slang::ast::ConversionExpression>().operand();
                    }
                    if (cur && cur->kind == slang::ast::ExpressionKind::Assignment) {
                        const auto& assign =
                            cur->as<slang::ast::AssignmentExpression>();
                        if (assign.isLValueArg()) {
                            cur = &assign.left();
                            while (cur && cur->kind ==
                                       slang::ast::ExpressionKind::Conversion) {
                                cur = &cur->as<slang::ast::ConversionExpression>()
                                        .operand();
                            }
                        }
                    }
                    if (cur != nullptr) {
                        if (cur->syntax != nullptr) {
                            bind_text = cur->syntax->toString();
                        } else if (auto ve =
                                       cur->as_if<slang::ast::ValueExpressionBase>()) {
                            bind_text = std::string(ve->symbol.name);
                        }
                    }
                }
                idef.port_bindings[std::string(conn->port.name)] = bind_text;
            }

            for (auto p : inst.body.getParameters()) {
                auto param = p->symbol.as_if<slang::ast::ParameterSymbol>();
                if (!param) continue;
                idef.param_bindings[std::string(p->symbol.name)] =
                    param->getValue().toString();
            }

            mod.instances.push_back(std::move(idef));
        }
    }

    template <typename Fn>
    void visitScopeSymbols(const slang::ast::Scope& scope, Fn&& fn) {
        for (auto& sym : scope.members()) {
            if (sym.kind == slang::ast::SymbolKind::GenerateBlock) {
                const auto& gb = sym.as<slang::ast::GenerateBlockSymbol>();
                if (!gb.isUninstantiated) {
                    visitScopeSymbols(gb, fn);
                }
            } else if (sym.kind == slang::ast::SymbolKind::GenerateBlockArray) {
                const auto& gba = sym.as<slang::ast::GenerateBlockArraySymbol>();
                for (const slang::ast::Symbol& member : gba.members()) {
                    if (member.kind == slang::ast::SymbolKind::GenerateBlock) {
                        const auto& gb = member.as<slang::ast::GenerateBlockSymbol>();
                        if (!gb.isUninstantiated) {
                            visitScopeSymbols(gb, fn);
                        }
                    }
                }
            } else {
                fn(sym);
            }
        }
    }

    // Procedural blocks in the body scope (including instantiated generate blocks).
    // Walk the Slang AST (ast::Statement from ProceduralBlockSymbol::getBody())
    // to produce the additive Stmt/Expr IR, keeping body_ir as a lightweight
    // source-of-truth string placeholder for MVP.
    void extractBlocks(const slang::ast::InstanceBodySymbol& body,
                       ir::IRModule& mod,
                       const slang::analysis::AnalyzedScope* analyzedScope) {
        // Module prefix for hierarchical signal names
        std::string mod_prefix = mod.name + '.';

        // Build a map from ProceduralBlockSymbol* to AnalyzedProcedure for fast lookup
        // (used for sensitivity list extraction - optional for MVP)
        std::unordered_map<const slang::ast::ProceduralBlockSymbol*, const slang::analysis::AnalyzedProcedure*> procMap;
        if (analyzedScope) {
            for (const auto& ap : analyzedScope->procedures) {
                if (ap.analyzedSymbol->kind == slang::ast::SymbolKind::ProceduralBlock) {
                    procMap[&ap.analyzedSymbol->as<slang::ast::ProceduralBlockSymbol>()] = &ap;
                }
            }
        }

        visitScopeSymbols(body, [&](const slang::ast::Symbol& sym) {
            if (sym.kind != slang::ast::SymbolKind::ProceduralBlock) return;
            auto& block = sym.as<slang::ast::ProceduralBlockSymbol>();

            ir::ProceduralBlock pb;
            pb.type = blockTypeFromSlang(block.procedureKind);
            if (compilation_ && block.location) {
                if (const auto* sm = compilation_->getSourceManager()) {
                    pb.loc.file = std::string(sm->getFileName(block.location));
                    pb.loc.line = static_cast<uint32_t>(sm->getLineNumber(block.location));
                    pb.loc.col = static_cast<uint32_t>(sm->getColumnNumber(block.location));
                }
            }
            pb.body_ir = block.getBody().syntax ?
                block.getBody().syntax->toString() : "";

            // Walk the AST tree to populate pb.body (additive only).
            // This is the critical path - must work even without analyzedScope.
            extractStmts(block.getBody(), pb.body, mod_prefix);

            // Extract timing events from the procedural block's TimingControl.
            // Populates pb.events with (signal, edge) pairs from @(posedge clk),
            // @(negedge n), or @(level_sensitive_signal), replacing the brittle
            // sensitivity_list[0].rfind("posedge ") hack used downstream.
            if (const auto* timing = leadingEventControl(block.getBody())) {
                extractEvents(*timing, pb.events, mod_prefix);
            }

            // Also seed sensitivity_list from the analysis when available (for MVP).
            auto it = procMap.find(&block);
            if (it != procMap.end()) {
                const auto& sensList = it->second->getSensitivityList();
                for (const auto& readRange : sensList.reads) {
                    if (readRange.symbol) {
                        pb.sensitivity_list.push_back(mod_prefix + std::string(readRange.symbol->name));
                    }
                }
                if (sensList.timingControl && sensList.kind == slang::analysis::SensitivityList::Kind::Explicit) {
                    // Already captured above in pb.events; keep this path for
                    // future fallback use of the raw sensitivity list.
                }
            }

            mod.procedural_blocks.push_back(std::move(pb));
        });

        // T-008: Extract continuous assignments (assign out = expr;) as implicit always_comb
        // In Slang, these are ContinuousAssignSymbol objects with a Driver expression.
        extractContinuousAssignments(body, mod, mod_prefix);
    }

    void extractContinuousAssignments(const slang::ast::InstanceBodySymbol& body,
                                       ir::IRModule& mod,
                                       const std::string& mod_prefix) {
        visitScopeSymbols(body, [&](const slang::ast::Symbol& sym) {
            if (sym.kind != slang::ast::SymbolKind::ContinuousAssign) return;
            auto& cassign = sym.as<slang::ast::ContinuousAssignSymbol>();

            // Continuous assignments are equivalent to always_comb processes
            ir::ProceduralBlock pb;
            pb.type = ir::BlockType::AlwaysComb;
            if (compilation_ && cassign.location) {
                if (const auto* sm = compilation_->getSourceManager()) {
                    pb.loc.file = std::string(sm->getFileName(cassign.location));
                    pb.loc.line = static_cast<uint32_t>(sm->getLineNumber(cassign.location));
                    pb.loc.col = static_cast<uint32_t>(sm->getColumnNumber(cassign.location));
                }
            }

            // Extract the assignment expression
            const auto& assignExpr = cassign.getAssignment();
            std::string body_ir = assignExpr.syntax ? assignExpr.syntax->toString() : "";
            pb.body_ir = body_ir;

            // Build IR statement for the assignment
            extractContinuousAssignStmt(assignExpr, pb.body, mod_prefix);

            // Continuous assignments schedule like always_comb (Event region)
            // No explicit timing control - these are implicit always_comb
            mod.procedural_blocks.push_back(std::move(pb));
        });
    }

    void extractContinuousAssignStmt(const slang::ast::Expression& expr,
                                      std::vector<std::unique_ptr<ir::Stmt>>& out,
                                      const std::string& mod_prefix) {
        using EK = slang::ast::ExpressionKind;
        if (expr.kind == EK::Assignment) {
            auto& ae = static_cast<const slang::ast::AssignmentExpression&>(expr);
            const auto& lhsExpr = ae.left();
            std::string target_name;
            if (lhsExpr.kind == EK::NamedValue) {
                auto& nv = static_cast<const slang::ast::NamedValueExpression&>(lhsExpr);
                target_name = mod_prefix + std::string(nv.symbol.name);
            } else if (lhsExpr.kind == EK::HierarchicalValue) {
                auto& hv = static_cast<const slang::ast::HierarchicalValueExpression&>(lhsExpr);
                target_name = mod_prefix + std::string(hv.symbol.name);
            } else {
                return; // Skip complex LHS
            }

            // Check for conditional (?:) on RHS - convert to If statement
            if (ae.right().kind == EK::ConditionalOp) {
                auto& condExpr = static_cast<const slang::ast::ConditionalExpression&>(ae.right());
                auto if_stmt = std::make_unique<ir::Stmt>();
                if_stmt->kind = ir::StmtKind::If;
                if_stmt->cond = extractExpr(*condExpr.conditions[0].expr, mod_prefix);
                auto then_stmt = std::make_unique<ir::Stmt>();
                then_stmt->kind = ir::StmtKind::Assign;
                then_stmt->target = target_name;
                then_stmt->value = extractExpr(condExpr.left(), mod_prefix);
                if_stmt->then_stmt = std::move(then_stmt);
                auto else_stmt = std::make_unique<ir::Stmt>();
                else_stmt->kind = ir::StmtKind::Assign;
                else_stmt->target = target_name;
                else_stmt->value = extractExpr(condExpr.right(), mod_prefix);
                if_stmt->else_stmt = std::move(else_stmt);
                out.push_back(std::move(if_stmt));
            } else {
                auto s = std::make_unique<ir::Stmt>();
                s->kind = ir::StmtKind::Assign;
                s->target = target_name;
                s->value = extractExpr(ae.right(), mod_prefix);
                out.push_back(std::move(s));
            }
        }
    }

    // Extract the leading TimingControl from a Statement (the @(...) part of an
    // always_ff @(posedge clk) block, for example).
    static const slang::ast::TimingControl* leadingEventControl(
        const slang::ast::Statement& stmt) {
        if (stmt.kind == slang::ast::StatementKind::Timed)
            return &static_cast<const slang::ast::TimedStatement&>(stmt).timing;
        return nullptr;
    }

    // Helper: resolve a lvalue expression to its simplest name (prefixed).
    static std::string lvalueName(const slang::ast::Expression& expr,
                                  const std::string& mod_prefix) {
        using EK = slang::ast::ExpressionKind;
        if (expr.kind == EK::NamedValue) {
            return mod_prefix +
                   std::string(static_cast<const slang::ast::NamedValueExpression&>(expr).symbol.name);
        }
        if (expr.kind == EK::HierarchicalValue) {
            return mod_prefix +
                   std::string(static_cast<const slang::ast::HierarchicalValueExpression&>(expr).symbol.name);
        }
        return "";
    }

    // Recursively walk a TimingControl and collect SensEvent entries.
    static void extractEvents(const slang::ast::TimingControl& tc,
                              std::vector<ir::SensEvent>& out,
                              const std::string& mod_prefix) {
        using TK = slang::ast::TimingControlKind;
        switch (tc.kind) {
        case TK::SignalEvent: {
            auto& sec = static_cast<const slang::ast::SignalEventControl&>(tc);
            ir::SensEvent se;
            se.signal = lvalueName(sec.expr, mod_prefix);
            se.edge = edgeFromSlang(sec.edge);
            out.push_back(std::move(se));
            break;
        }
        case TK::EventList: {
            for (auto* child : static_cast<const slang::ast::EventListControl&>(tc).events)
                extractEvents(*child, out, mod_prefix);
            break;
        }
        default:
            // ImplicitEvent (always_comb/@*), Delay, etc. — no useful sens events.
            break;
        }
    }

    static ir::Edge edgeFromSlang(slang::ast::EdgeKind edge) {
        using E = slang::ast::EdgeKind;
        switch (edge) {
        case E::PosEdge:  return ir::Edge::Pos;
        case E::NegEdge:  return ir::Edge::Neg;
        case E::BothEdges: return ir::Edge::Both;
        default:          return ir::Edge::None;
        }
    }

    // Walk a Slang ast::Statement and fill pb.body with additive Stmt entries.
    static void extractStmts(const slang::ast::Statement& stmt,
                             std::vector<std::unique_ptr<ir::Stmt>>& out,
                             const std::string& mod_prefix = "") {
        switch (stmt.kind) {
        case slang::ast::StatementKind::ProceduralAssign: {
            auto& pa = static_cast<const slang::ast::ProceduralAssignStatement&>(stmt);
            // The assignment expression is an AssignmentExpression (or could be other kinds).
            const auto* assignExpr = pa.assignment.as_if<slang::ast::AssignmentExpression>();
            if (!assignExpr) {
                // Fallback: keep body_ir; skip IR.
                break;
            }
            // Target is the LHS variable name (extract from NamedValue/HierarchicalValue)
            const auto& lhsExpr = assignExpr->left();
            std::string target_name;
            if (lhsExpr.kind == slang::ast::ExpressionKind::NamedValue) {
                auto& nv = static_cast<const slang::ast::NamedValueExpression&>(lhsExpr);
                target_name = mod_prefix + std::string(nv.symbol.name);
            } else if (lhsExpr.kind == slang::ast::ExpressionKind::HierarchicalValue) {
                auto& hv = static_cast<const slang::ast::HierarchicalValueExpression&>(lhsExpr);
                target_name = mod_prefix + std::string(hv.symbol.name);
            } else {
                // Fallback: keep body_ir; skip IR for complex LHS
                break;
            }
            // Check if RHS is a conditional expression - convert to If statement
            if (assignExpr->right().kind == slang::ast::ExpressionKind::ConditionalOp) {
                auto& condExpr = static_cast<const slang::ast::ConditionalExpression&>(assignExpr->right());
                // Emit: if (cond) { target = then; } else { target = else; }
                auto if_stmt = std::make_unique<ir::Stmt>();
                if_stmt->kind = ir::StmtKind::If;
                if_stmt->cond = extractExpr(*condExpr.conditions[0].expr, mod_prefix);
                // then branch: target = then_expr
                auto then_stmt = std::make_unique<ir::Stmt>();
                then_stmt->kind = ir::StmtKind::Assign;
                then_stmt->target = target_name;
                then_stmt->value = extractExpr(condExpr.left(), mod_prefix);
                if_stmt->then_stmt = std::move(then_stmt);
                // else branch: target = else_expr
                auto else_stmt = std::make_unique<ir::Stmt>();
                else_stmt->kind = ir::StmtKind::Assign;
                else_stmt->target = target_name;
                else_stmt->value = extractExpr(condExpr.right(), mod_prefix);
                if_stmt->else_stmt = std::move(else_stmt);
                out.push_back(std::move(if_stmt));
            } else {
                // Simple assignment
                auto s = std::make_unique<ir::Stmt>();
                s->kind = assignExpr->isNonBlocking() ? ir::StmtKind::NBA : ir::StmtKind::Assign;
                s->target = target_name;
                s->value = extractExpr(assignExpr->right(), mod_prefix);
                out.push_back(std::move(s));
            }
            break;
        }
        case slang::ast::StatementKind::Conditional: {
            auto& cond = static_cast<const slang::ast::ConditionalStatement&>(stmt);
            // if-then-else
            auto s = std::make_unique<ir::Stmt>();
            s->kind = ir::StmtKind::If;
            s->cond = extractExpr(*cond.conditions[0].expr, mod_prefix);
            s->then_stmt = extractStmt(cond.ifTrue, mod_prefix);
            s->else_stmt = cond.ifFalse ? extractStmt(*cond.ifFalse, mod_prefix) : nullptr;
            out.push_back(std::move(s));
            break;
        }
        case slang::ast::StatementKind::Case: {
            auto& cs = static_cast<const slang::ast::CaseStatement&>(stmt);
            // Lower case/casez/casex into nested If/else-if/else chain so both
            // NativeSimEngine and LlvmMachineEmitter execute it accurately.
            std::unique_ptr<ir::Stmt> tail =
                cs.defaultCase ? extractStmt(*cs.defaultCase, mod_prefix) : nullptr;
            for (size_t idx = cs.items.size(); idx > 0; --idx) {
                const auto& item = cs.items[idx - 1];
                if (item.expressions.empty() || !item.stmt) continue;
                std::unique_ptr<ir::Expr> cond_expr;
                for (const auto* pat : item.expressions) {
                    if (!pat) continue;
                    auto eq = std::make_unique<ir::Expr>();
                    eq->kind = ir::ExprKind::Binary;
                    eq->op = '=';
                    eq->width = 1;
                    eq->lhs = extractExpr(cs.expr, mod_prefix);
                    eq->rhs = extractExpr(*pat, mod_prefix);
                    if (!cond_expr) {
                        cond_expr = std::move(eq);
                    } else {
                        auto or_expr = std::make_unique<ir::Expr>();
                        or_expr->kind = ir::ExprKind::Binary;
                        or_expr->op = '|';
                        or_expr->width = 1;
                        or_expr->lhs = std::move(cond_expr);
                        or_expr->rhs = std::move(eq);
                        cond_expr = std::move(or_expr);
                    }
                }
                if (!cond_expr) continue;
                auto if_stmt = std::make_unique<ir::Stmt>();
                if_stmt->kind = ir::StmtKind::If;
                if_stmt->cond = std::move(cond_expr);
                if_stmt->then_stmt = extractStmt(*item.stmt, mod_prefix);
                if_stmt->else_stmt = std::move(tail);
                tail = std::move(if_stmt);
            }
            if (tail) out.push_back(std::move(tail));
            break;
        }
        case slang::ast::StatementKind::ForLoop: {
            auto& fl = static_cast<const slang::ast::ForLoopStatement&>(stmt);
            extractStmts(fl.body, out, mod_prefix);
            break;
        }
        case slang::ast::StatementKind::WhileLoop: {
            auto& wl = static_cast<const slang::ast::WhileLoopStatement&>(stmt);
            auto if_stmt = std::make_unique<ir::Stmt>();
            if_stmt->kind = ir::StmtKind::If;
            if_stmt->cond = extractExpr(wl.cond, mod_prefix);
            if_stmt->then_stmt = extractStmt(wl.body, mod_prefix);
            out.push_back(std::move(if_stmt));
            break;
        }
        case slang::ast::StatementKind::Block: {
            auto& blk = static_cast<const slang::ast::BlockStatement&>(stmt);
            extractStmts(blk.body, out, mod_prefix);
            break;
        }
        case slang::ast::StatementKind::List: {
            auto& list = static_cast<const slang::ast::StatementList&>(stmt);
            for (auto* s : list.list)
                extractStmts(*s, out, mod_prefix);
            break;
        }
        case slang::ast::StatementKind::ProceduralDeassign: {
            auto& pd = static_cast<const slang::ast::ProceduralDeassignStatement&>(stmt);
            // Emit Deassign/Release based on whether target is a reg (deassign)
            // or a net/driven-by-assign (release).
            std::string target_name = lvalueName(pd.lvalue, mod_prefix);
            auto s = std::make_unique<ir::Stmt>();
            s->kind = ir::StmtKind::Deassign;  // stub: same semantics for MVP
            s->target = std::move(target_name);
            out.push_back(std::move(s));
            break;
        }
        // Slang v5.050 wraps single statements in begin...end as ExpressionStatement.
        // These are assignments that must be extracted into IR like ProceduralAssign.
        case slang::ast::StatementKind::ExpressionStatement: {
            auto& es = static_cast<const slang::ast::ExpressionStatement&>(stmt);
            if (es.expr.kind == slang::ast::ExpressionKind::Assignment) {
                const auto& assignExpr = static_cast<const slang::ast::AssignmentExpression&>(es.expr);
                const auto& lhsExpr = assignExpr.left();
                std::string target_name;
                if (lhsExpr.kind == slang::ast::ExpressionKind::NamedValue) {
                    auto& nv = static_cast<const slang::ast::NamedValueExpression&>(lhsExpr);
                    target_name = mod_prefix + std::string(nv.symbol.name);
                } else if (lhsExpr.kind == slang::ast::ExpressionKind::HierarchicalValue) {
                    auto& hv = static_cast<const slang::ast::HierarchicalValueExpression&>(lhsExpr);
                    target_name = mod_prefix + std::string(hv.symbol.name);
                } else {
                    break;
                }
                // Check if RHS is a conditional expression — convert to If statement
                // (mirrors the ProceduralAssign path at line ~379)
                if (assignExpr.right().kind == slang::ast::ExpressionKind::ConditionalOp) {
                    auto& condExpr = static_cast<const slang::ast::ConditionalExpression&>(assignExpr.right());
                    auto if_stmt = std::make_unique<ir::Stmt>();
                    if_stmt->kind = ir::StmtKind::If;
                    if_stmt->cond = extractExpr(*condExpr.conditions[0].expr, mod_prefix);
                    auto then_stmt = std::make_unique<ir::Stmt>();
                    then_stmt->kind = assignExpr.isNonBlocking() ? ir::StmtKind::NBA : ir::StmtKind::Assign;
                    then_stmt->target = target_name;
                    then_stmt->value = extractExpr(condExpr.left(), mod_prefix);
                    if_stmt->then_stmt = std::move(then_stmt);
                    auto else_stmt = std::make_unique<ir::Stmt>();
                    else_stmt->kind = assignExpr.isNonBlocking() ? ir::StmtKind::NBA : ir::StmtKind::Assign;
                    else_stmt->target = target_name;
                    else_stmt->value = extractExpr(condExpr.right(), mod_prefix);
                    if_stmt->else_stmt = std::move(else_stmt);
                    out.push_back(std::move(if_stmt));
                } else {
                    auto s = std::make_unique<ir::Stmt>();
                    s->kind = assignExpr.isNonBlocking() ? ir::StmtKind::NBA : ir::StmtKind::Assign;
                    s->target = std::move(target_name);
                    s->value = extractExpr(assignExpr.right(), mod_prefix);
                    out.push_back(std::move(s));
                }
            }
            break;
        }
        case slang::ast::StatementKind::Timed: {
            // T-P0: always_ff @(posedge clk) <body> wraps <body> in a Timed
            // statement — recurse into the inner statement so clocked blocks
            // extract IR instead of leaving pb.body empty.
            auto& ts = static_cast<const slang::ast::TimedStatement&>(stmt);
            extractStmts(ts.stmt, out, mod_prefix);
            break;
        }
        default: {
            // Empty / no-op / other kinds leave out.empty — the caller
            // decides whether to keep body_ir as the source-of-truth.
            break;
        }
        }
    }

    // Single-statement extraction used by If.then/else and Case items.
    static std::unique_ptr<ir::Stmt> extractStmt(const slang::ast::Statement& stmt,
                                                  const std::string& mod_prefix = "") {
        std::vector<std::unique_ptr<ir::Stmt>> tmp;
        extractStmts(stmt, tmp, mod_prefix);
        if (tmp.size() == 1) {
            return std::move(tmp[0]);
        }
        // Multiple statements (e.g., Block without braces) — wrap in Block.
        if (!tmp.empty()) {
            auto s = std::make_unique<ir::Stmt>();
            s->kind = ir::StmtKind::Block;
            s->sub = std::move(tmp);
            return s;
        }
        return nullptr;
    }

    // Extract an slang::ast::Expression into an IR Expr tree (unique_ptr).
    static std::unique_ptr<ir::Expr> extractExpr(const slang::ast::Expression& expr,
                                                  const std::string& mod_prefix = "") {
        using EK = slang::ast::ExpressionKind;
        auto out = std::make_unique<ir::Expr>();
        out->width = expr.type->getBitWidth();

        switch (expr.kind) {
        case EK::IntegerLiteral: {
            auto& lit = static_cast<const slang::ast::IntegerLiteral&>(expr);
            out->kind = ir::ExprKind::Const;
            const auto& svval = lit.getValue();
            // Use the SVInt's bit width (actual value width), not the resolved type width.
            // The resolved type may be context-dependent (e.g., 1 bit in some contexts),
            // while SVInt preserves the literal's original bit width (e.g., 8'h55 = 8 bits).
            int svvalBW = svval.getBitWidth();
            int literalWidth = svvalBW;
            uint64_t rawVal = svval.isSingleWord() ? svval.getRawPtr()[0] : 0;
            // Mask to the literal's width - this ensures we get the correct value
            // E.g., 8'h55 should give us 0x55 (85), not 0 or a truncated value
            if (literalWidth > 0 && literalWidth < 64) {
                rawVal &= (1ULL << literalWidth) - 1;
            }
            out->width = literalWidth;
            out->const_val = rawVal;
            out->name = "";
            out->op = 0;
            return out;
        }
        case EK::UnbasedUnsizedIntegerLiteral: {
            // Based literals (e.g. 8'h55) that are not context-constant-folded
            // arrive as UnbasedUnsizedIntegerLiteral, not IntegerLiteral.
            auto& lit =
                static_cast<const slang::ast::UnbasedUnsizedIntegerLiteral&>(expr);
            out->kind = ir::ExprKind::Const;
            const auto& svval = lit.getValue();
            int literalWidth = svval.getBitWidth();
            uint64_t rawVal = svval.isSingleWord() ? svval.getRawPtr()[0] : 0;
            if (literalWidth > 0 && literalWidth < 64) {
                rawVal &= (1ULL << literalWidth) - 1;
            }
            out->width = literalWidth;
            out->const_val = rawVal;
            out->name = "";
            out->op = 0;
            return out;
        }
        case EK::Conversion: {
            // Contextual typing wraps literals (e.g. 8'h55 into an 8-bit port) in a
            // synthesized Conversion expression; recurse to the operand literal.
            auto& conv = static_cast<const slang::ast::ConversionExpression&>(expr);
            return extractExpr(conv.operand(), mod_prefix);
        }
        case EK::NamedValue: {
            auto& nv = static_cast<const slang::ast::NamedValueExpression&>(expr);
            out->kind = ir::ExprKind::VarRef;
            out->name = mod_prefix + std::string(nv.symbol.name);
            out->const_val = 0;
            out->op = 0;
            return out;
        }
        case EK::HierarchicalValue: {
            auto& hv = static_cast<const slang::ast::HierarchicalValueExpression&>(expr);
            out->kind = ir::ExprKind::VarRef;
            out->name = mod_prefix + std::string(hv.symbol.name);
            out->const_val = 0;
            out->op = 0;
            return out;
        }
        case EK::UnaryOp: {
            auto& un = static_cast<const slang::ast::UnaryExpression&>(expr);
            out->kind = ir::ExprKind::Unary;
            out->width = expr.type->getBitWidth();
            // Map UnaryOperator → single-char op: BitwiseNot='~', LogicalNot='!', etc.
            using UOp = slang::ast::UnaryOperator;
            switch (un.op) {
            case UOp::BitwiseNot: out->op = '~'; break;
            case UOp::LogicalNot: out->op = '!'; break;
            case UOp::Preincrement: out->op = '+'; break;  // prefix ++
            case UOp::Predecrement: out->op = '-'; break;  // prefix --
            case UOp::Postincrement: out->op = '+'; break; // postfix ++
            case UOp::Postdecrement: out->op = '-'; break; // postfix --
            default: out->op = 0; break;
            }
            out->lhs = extractExpr(un.operand(), mod_prefix);
            return out;
        }
        case EK::BinaryOp: {
            auto& bin = static_cast<const slang::ast::BinaryExpression&>(expr);
            out->kind = ir::ExprKind::Binary;
            out->width = expr.type->getBitWidth();
            // Map BinaryOperator → single-char op
            using BOp = slang::ast::BinaryOperator;
            switch (bin.op) {
            case BOp::Add: out->op = '+'; break;
            case BOp::Subtract: out->op = '-'; break;
            case BOp::Multiply: out->op = '*'; break;
            case BOp::Divide: out->op = '/'; break;
            case BOp::Mod: out->op = '%'; break;
            case BOp::BinaryAnd: out->op = '&'; break;
            case BOp::BinaryOr: out->op = '|'; break;
            case BOp::BinaryXor: out->op = '^'; break;
            case BOp::Equality: out->op = '='; break;   // ==
            case BOp::Inequality: out->op = '!'; break; // !=
            case BOp::GreaterThanEqual: out->op = '>'; break; // >=
            case BOp::GreaterThan: out->op = '>'; break;     // >
            case BOp::LessThanEqual: out->op = '<'; break;   // <=
            case BOp::LessThan: out->op = '<'; break;        // <
            case BOp::LogicalAnd: out->op = '&'; break;      // &&
            case BOp::LogicalOr: out->op = '|'; break;       // ||
            case BOp::LogicalShiftLeft: out->op = 'L'; break;  // <<
            case BOp::LogicalShiftRight: out->op = 'R'; break; // >>
            case BOp::ArithmeticShiftLeft: out->op = 'L'; break;  // <<< (same as logical shift for unsigned)
            case BOp::ArithmeticShiftRight: out->op = 'R'; break;  // >>>
            default: out->op = 0; break;
            }
            out->lhs = extractExpr(bin.left(), mod_prefix);
            out->rhs = extractExpr(bin.right(), mod_prefix);
            return out;
        }
        case EK::Assignment: {
            // Compound or plain assignment inside an expression context — treat as Binary
            // with op from AssignmentExpression::op (optional), else '='.
            auto& ae = static_cast<const slang::ast::AssignmentExpression&>(expr);
            out->kind = ir::ExprKind::Binary;
            out->width = expr.type->getBitWidth();
            if (ae.op) {
                auto txt = slang::ast::OpInfo::getText(*ae.op);
                out->op = txt.empty() ? '=' : txt[0];
            } else {
                out->op = '=';
            }
            out->lhs = extractExpr(ae.left(), mod_prefix);
            out->rhs = extractExpr(ae.right(), mod_prefix);
            return out;
        }
        case EK::ConditionalOp: {
            // Ternary ?: — For T-007: convert to If statement structure.
            // The caller (extractStmts) handles ternary in assignment context.
            // Here we just return a placeholder.
            out->kind = ir::ExprKind::Const;
            out->const_val = 0;
            out->width = 1;
            out->name = "";
            out->op = 0;
            return out;
        }
        case EK::Concatenation: {
            // Concatenation {a, b, ...} — map to nested (a << width_b) | b
            // Widths sourced from Slang type metadata (not IR width fields).
            auto& concat = static_cast<const slang::ast::ConcatenationExpression&>(expr);
            auto operands = concat.operands();
            size_t total_width = expr.type ? expr.type->getBitWidth() : 0;
            (void)total_width; // validate later if needed
            // Process first element as the base
            auto first = extractExpr(*operands[0], mod_prefix);
            // Chain the rest: (first << next_width) | next_expr
            for (size_t i = 1; i < operands.size(); ++i) {
                auto next = extractExpr(*operands[i], mod_prefix);
                // Compute shift amount from Slang type metadata
                size_t shift_amount = operands[i]->type->getBitWidth();
                // Create shift expression: first << shift_amount
                auto shift = std::make_unique<ir::Expr>();
                shift->kind = ir::ExprKind::Binary;
                shift->op = 'L';
                shift->width = first->width + shift_amount;
                shift->lhs = std::move(first);
                // Create a constant for the shift amount
                auto shift_const = std::make_unique<ir::Expr>();
                shift_const->kind = ir::ExprKind::Const;
                shift_const->const_val = shift_amount;
                shift_const->width = shift_amount;
                shift->rhs = std::move(shift_const);
                // Create binary expression: (shifted) | next
                auto bin = std::make_unique<ir::Expr>();
                bin->kind = ir::ExprKind::Binary;
                bin->op = '|';
                bin->width = shift->width > next->width ? shift->width : next->width;
                bin->lhs = std::move(shift);
                bin->rhs = std::move(next);
                first = std::move(bin);
            }
            out = std::move(first);
            break;
        }
        default: {
            // Fallback: keep body_ir from the source syntax; leave IR Expr zeroed.
            out->kind = ir::ExprKind::Const;
            out->const_val = 0;
            out->width = 1;
            out->name = "";
            out->op = 0;
            return out;
        }
        }
        return out;
    }

    // Helper: map Slang ArgumentDirection to IR PortDef::Dir
    static ir::PortDef::Dir dirFromSlang(slang::ast::ArgumentDirection dir) {
        switch (dir) {
        case slang::ast::ArgumentDirection::In:
            return ir::PortDef::Dir::Input;
        case slang::ast::ArgumentDirection::Out:
            return ir::PortDef::Dir::Output;
        case slang::ast::ArgumentDirection::InOut:
        case slang::ast::ArgumentDirection::Ref:
            return ir::PortDef::Dir::Inout;
        }
        return ir::PortDef::Dir::Input;
    }

    static ir::BlockType blockTypeFromSlang(slang::ast::ProceduralBlockKind kind) {
        switch (kind) {
        case slang::ast::ProceduralBlockKind::Initial:
            return ir::BlockType::Initial;
        case slang::ast::ProceduralBlockKind::AlwaysComb:
            return ir::BlockType::AlwaysComb;
        case slang::ast::ProceduralBlockKind::AlwaysFF:
            return ir::BlockType::AlwaysFF;
        case slang::ast::ProceduralBlockKind::AlwaysLatch:
            return ir::BlockType::AlwaysLatch;
        case slang::ast::ProceduralBlockKind::Always:
        case slang::ast::ProceduralBlockKind::Final:
            return ir::BlockType::EventControlled;
        }
        return ir::BlockType::EventControlled;
    }

    };

std::unique_ptr<ISlangAdapter> create_adapter() {
    return std::make_unique<SlangAdapter>();
}

} // namespace frontend
} // namespace devsil
