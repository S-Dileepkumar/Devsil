// T-007 diagnostic: Debug the concatenation IR structure
#include "../../src/runtime/engine.h"
#include "../../src/frontend/adapter.h"
#include "../../src/core/ir.h"
#include <iostream>
#include <iomanip>

using devsil::frontend::create_adapter;
using devsil::ir::Expr;
using devsil::ir::Stmt;
using devsil::ir::IRModule;
using devsil::ir::BlockType;
using devsil::ir::ExprKind;
using devsil::ir::PortDef;
using devsil::ir::StmtKind;

void print_expr(const Expr* expr, int indent = 0, const char* label = nullptr) {
    if (!expr) {
        std::string label_str = label ? std::string(" (label: ") + label + ")" : "";
        std::cout << std::string(indent, ' ') << "nullptr" << label_str << "\n";
        return;
    }
    std::string pad(indent, ' ');
    std::string label_str = label ? std::string(" (label=") + label + ")" : " (label=none)";
    std::cout << pad << "Expr:" << label_str << "\n";
    std::cout << pad << "  kind: " << static_cast<int>(expr->kind) << "\n";
    std::cout << pad << "  width: " << expr->width << "\n";
    if (expr->kind == ExprKind::Const) {
        std::cout << pad << "  const_val: " << expr->const_val << "\n";
    } else if (expr->kind == ExprKind::VarRef) {
        std::cout << pad << "  name: " << expr->name << "\n";
    } else if (expr->kind == ExprKind::Unary) {
        std::cout << pad << "  op: '" << expr->op << "'\n";
    } else if (expr->kind == ExprKind::Binary) {
        std::cout << pad << "  op: '" << expr->op << "' (int=" << (int)expr->op << ")\n";
    }
    std::cout << pad << "  lhs:\n";
    print_expr(expr->lhs.get(), indent + 4);
    std::cout << pad << "  rhs:\n";
    print_expr(expr->rhs.get(), indent + 4);
}

void print_stmt(const Stmt* stmt, int indent = 0) {
    if (!stmt) {
        std::cout << std::string(indent, ' ') << "nullptr\n";
        return;
    }
    std::string pad(indent, ' ');
    std::cout << pad << "Stmt:\n";
    std::cout << pad << "  kind: " << static_cast<int>(stmt->kind) << "\n";
    if (stmt->kind == StmtKind::Assign || stmt->kind == StmtKind::NBA) {
        std::cout << pad << "  target: " << stmt->target << "\n";
        std::cout << pad << "  value:\n";
        print_expr(stmt->value.get());
    } else if (stmt->kind == StmtKind::If) {
        std::cout << pad << "  cond:\n";
        print_expr(stmt->cond.get(), indent + 4);
        std::cout << pad << "  then_stmt:\n";
        print_stmt(stmt->then_stmt.get(), indent + 4);
        std::cout << pad << "  else_stmt:\n";
        print_stmt(stmt->else_stmt.get(), indent + 4);
    } else if (stmt->kind == StmtKind::Block) {
        std::cout << pad << "  sub-statements:\n";
        for (const auto& sub : stmt->sub) {
            print_stmt(sub.get(), indent + 4);
        }
    }
}

void print_module(const IRModule& mod) {
    std::cout << "\n=== Module: " << mod.name << " ===\n";
    std::cout << "Ports:\n";
    for (const auto& port : mod.ports) {
        std::cout << "  " << port.name << " [" << port.width << "] "
                  << (port.direction == PortDef::Dir::Input ? "in" : "out") << "\n";
    }
    std::cout << "Signals:\n";
    for (const auto& sig : mod.signals) {
        std::cout << "  " << sig.name << " [" << sig.width << "]\n";
    }
    std::cout << "Procedural blocks:\n";
    for (const auto& pb : mod.procedural_blocks) {
        std::cout << "  body type: " << static_cast<int>(pb.type) << " ("
                  << (pb.type == BlockType::AlwaysComb ? "AlwaysComb" :
                      pb.type == BlockType::Initial ? "Initial" :
                      pb.type == BlockType::AlwaysFF ? "AlwaysFF" : "Other") << ")\n";
        for (const auto& stmt : pb.body) {
            print_stmt(stmt.get(), 8);
        }
    }
}

int main() {
    auto adapter = create_adapter();
    if (!adapter) {
        std::cerr << "Failed to create adapter\n";
        return 1;
    }

    std::string sv_path = "tests/specimens/always_comb_block.sv";
    auto unit = adapter->parse({sv_path});

    if (!unit.diagnostics.empty()) {
        std::cerr << "Diagnostics:\n";
        for (const auto& diag : unit.diagnostics) {
            std::cerr << "  " << static_cast<int>(diag.severity) << ": " << diag.message << "\n";
        }
    }

    if (unit.top_module_name == "always_comb_block" && unit.modules.count("always_comb_block")) {
        print_module(unit.modules.at("always_comb_block"));
    } else {
        std::cerr << "Error: top_module_name='" << unit.top_module_name << "'\n";
        for (const auto& [name, mod] : unit.modules) {
            print_module(mod);
        }
    }

    return 0;
}