#pragma once
// dpi_adapter.h — DPI-C elaboration adapter
// T-017: parse import "DPI-C" / export "DPI-C" declarations;
// build symbol table of foreign functions; validate types against marshalling table;
// DDPI- diagnostics for unsupported mappings (4-state in import "DPI" pure/context restrictions per §35.5.4).

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <unordered_set>

namespace devsil {
namespace frontend {

// Forward declarations
struct ParsedDPIFunction;
struct DPISymbolTable;
enum class DDPIStatus;

// Severity codes for DPI diagnostics (T-017)
enum class DDPISeverity {
    Error,    // e.g., DVL-1101, DDPI-2001, DDPI-2002
    Warning,  // e.g., DDPI-2003
    Info
};

// DPI function signature information
struct DPIFuncSig {
    std::string name;
    // Return type: 0 = void, 1 = int, 2 = logic, etc.
    int return_type;
    // Parameter types
    std::vector<int> param_types;
    // Marshalling information
    std::vector<std::string> param_marshall_rules;
    // Whether this is a context function
    bool is_context = false;
    // Whether this is a pure function
    bool is_pure = false;
};

// DPI symbol table entry
struct DPISymbol {
    std::string name;
    DPIFuncSig sig;
    bool is_imported = false;
    bool is_exported = false;
    std::string library_name;  // for imported functions
};

// DPI symbol table (global for the compilation unit)
struct DPISymbolTable {
    std::unordered_map<std::string, DPISymbol> symbols;
    std::unordered_set<std::string> imported_libraries;
};

// DDPI status result
enum class DDPIStatus {
    OK,               // Success
    ImportLibraryNotFound,  // Library not found at elaboration
    InvalidMarshalling,   // Type mapping not supported
    ContextFunctionRestriction,  // context functions with time ops
    PureFunctionWith4State,  // 4-state args to pure import functions
    UnknownFunction,    // Unknown DPI declaration
};

// DDPI diagnostic result
struct DDPIDiagnostic {
    DDPISeverity severity;
    std::string code;        // e.g., DDPI-2001, DDPI-2002, DDPI-2003
    std::string message;
    std::string hint;        // Actionable fix suggestion
    int ieee_clause = 0;     // IEEE 1800-2017 clause number
};

// Parse DPI declarations from Verilog/SystemVerilog module
// Returns populated DPISymbolTable and any diagnostics
DDPIStatus parse_dpi_declarations(
    const std::string& source_file,
    DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics);

// Validate a DPI function's type marshalling
// Returns DDPIStatus indicating success or failure
DDPIStatus validate_marshalling(
    const DPIFuncSig& sig,
    const DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics);

// Export the symbol table for use in later phases
DPISymbolTable export_symbol_table(DPISymbolTable& local_table);

// Check if a library can be found at elaboration time
bool check_library_availability(const std::string& library_name);

// ------------------------------------------------------------
// Internal helper: parse a single import "DPI-C" declaration
// ------------------------------------------------------------
DDPIStatus parse_import_dpi(
    const std::string& line,
    DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics);

// Internal helper: parse a single export "DPI-C" declaration
// ------------------------------------------------------------
DDPIStatus parse_export_dpi(
    const std::string& line,
    DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics);

// ------------------------------------------------------------
// Internal helper: validate 4-state restrictions per IEEE 1800-2017 §35.5.4
// ------------------------------------------------------------
DDPIStatus validate_4state_restriction(
    const std::string& arg_type,
    bool is_context,
    std::vector<DDPIDiagnostic>& diagnostics);

// ------------------------------------------------------------
// Internal helper: check pure function restrictions
// ------------------------------------------------------------
DDPIStatus validate_pure_restriction(
    const DPIFuncSig& sig,
    std::vector<DDPIDiagnostic>& diagnostics);

// ------------------------------------------------------------
// Internal helper: build the marshalling table
// ------------------------------------------------------------
std::map<std::string, std::string> build_marshalling_table();

}  // namespace frontend
}  // namespace devsil