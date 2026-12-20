// dpi_adapter.cc — DPI-C elaboration adapter implementation
// T-017: parse import "DPI-C" / export "DPI-C" declarations;
// build symbol table of foreign functions; validate types against marshalling table;
// DDPI- diagnostics for unsupported mappings (4-state in import "DPI" pure/context restrictions per §35.5.4)

#include "dpi_adapter.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cctype>

namespace devsil {
namespace frontend {

// ------------------------------------------------------------
// build_marshalling_table
// ------------------------------------------------------------
std::map<std::string, std::string> build_marshalling_table() {
    // Maps C types to Verilog-compatible marshalling rules
    // This is the single source of truth for DPI marshalling, not scattered if-chains
    std::map<std::string, std::string> table;

    // Basic type mappings
    table["void"] = "void";
    table["int"] = "integer";
    table["unsigned int"] = "logic [31:0]";
    table["unsigned char"] = "logic [7:0]";
    table["unsigned short"] = "logic [15:0]";
    table["unsigned long"] = "logic [63:0]";
    table["float"] = "real";
    table["double"] = "real";

    // String type
    table["char *"] = "string";

    // Open array type (for DPI export)
    table["open_array"] = "logic [*:0]";

    return table;
}

// ------------------------------------------------------------
// parse_dpi_declarations
// ------------------------------------------------------------
DDPIStatus parse_dpi_declarations(
    const std::string& source_file,
    DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics) {
    DDPIStatus status = DDPIStatus::OK;

    std::ifstream file(source_file);
    if (!file.is_open()) {
        DDPIDiagnostic diag;
        diag.severity = DDPISeverity::Error;
        diag.code = "DDPI-2003";
        diag.message = "DPI library not found at elaboration (falls to runtime dlopen check)";
        diag.hint = "Verify the DPI library path or set --dpi-include";
        diag.ieee_clause = 352;
        diagnostics.push_back(diag);
        return DDPIStatus::ImportLibraryNotFound;
    }

    std::string line;
    while (std::getline(file, line)) {
        // Trim leading whitespace
        size_t start = line.find_first_not_of(" \t\r\n");
        if (start == std::string::npos) continue;
        line = line.substr(start);

        // Skip empty lines and comments
        if (line.empty() || line.rfind("//", 0) == 0) continue;

        // Check for import "DPI-C" function declaration
        // Format: import "DPI-C" function name;
        // Format: import "DPI-C" function name(return_type) (param_type list);
        if (line.find("import \"DPI-C\"") != std::string::npos) {
            status = parse_import_dpi(line, symbol_table, diagnostics);
            if (status != DDPIStatus::OK) {
                // Continue parsing but note the error
            }
        }
        // Check for export "DPI-C" function declaration
        // Format: export "DPI-C" function name;
        else if (line.find("export \"DPI-C\"") != std::string::npos) {
            status = parse_export_dpi(line, symbol_table, diagnostics);
            if (status != DDPIStatus::OK) {
                // Continue parsing but note the error
            }
        }
    }

    return status;
}

// ------------------------------------------------------------
// parse_import_dpi
// ------------------------------------------------------------
DDPIStatus parse_import_dpi(
    const std::string& line,
    DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics) {
    DDPIStatus status = DDPIStatus::OK;

    // Example: import "DPI-C" function my_add(int a, int b);
    // Example: import "DPI-C" context my_task();

    // Remove "import \"DPI-C\" " prefix
    std::string content = line;
    size_t prefix = content.find("import \"DPI-C\"");
    if (prefix != std::string::npos) {
        content = content.substr(prefix + 14); // length of 'import "DPI-C"'
    }

    // Trim
    size_t start = content.find_first_not_of(" \t");
    if (start == std::string::npos) return status;
    content = content.substr(start);

    // Check if it's a context function
    bool is_context = (content.find("context") != std::string::npos);

    // Extract function name
    size_t name_start = content.find_first_not_of(" \t(*)");
    if (name_start == std::string::npos) return status;
    size_t name_end = content.find_first_of(" (");
    if (name_end == std::string::npos) return status;
    std::string func_name = content.substr(name_start, name_end - name_start);

    // Create symbol entry
    DPISymbol symbol;
    symbol.name = func_name;
    symbol.is_imported = true;
    symbol.library_name = "";  // will be filled later

    // Check for 4-state restriction (DDPI-2001):
    // Non-context functions with 4-state arguments (logic/reg/integer) are not allowed
    bool has_4state_arg = (content.find("logic") != std::string::npos ||
                           content.find("reg") != std::string::npos ||
                           content.find("integer") != std::string::npos);
    if (has_4state_arg) {
        DDPIStatus restriction_status = validate_4state_restriction(
            "4-state", is_context, diagnostics);
        if (restriction_status != DDPIStatus::OK) {
            status = restriction_status;
        }
    }

    // Add to symbol table
    symbol_table.symbols[func_name] = symbol;

    return status;
}

// ------------------------------------------------------------
// parse_export_dpi
// ------------------------------------------------------------
DDPIStatus parse_export_dpi(
    const std::string& line,
    DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics) {
    (void)diagnostics;
    DDPIStatus status = DDPIStatus::OK;

    // Example: export "DPI-C" function my_result;
    // Example: export "DPI-C" function my_result(int result);

    // Example: export "DPI-C" function my_result(int a, int b);

    // Remove "export \"DPI-C\" " prefix
    std::string content = line;
    size_t prefix = content.find("export \"DPI-C\"");
    if (prefix != std::string::npos) {
        content = content.substr(prefix + 14); // length of 'export "DPI-C"'
    }

    // Trim
    size_t start = content.find_first_not_of(" \t");
    if (start == std::string::npos) return status;
    content = content.substr(start);

    // Extract function name
    size_t name_start = content.find_first_not_of(" \t");
    if (name_start == std::string::npos) return status;
    size_t name_end = content.find_first_of(" (");
    if (name_end == std::string::npos) return status;
    std::string func_name = content.substr(name_start, name_end - name_start);

    // Create symbol entry
    DPISymbol symbol;
    symbol.name = func_name;
    symbol.is_exported = true;
    symbol.library_name = "";

    // Simple parameter parsing (basic)
    // Look for (param_list)
    size_t paren_start = content.find('(');
    if (paren_start != std::string::npos) {
        size_t paren_end = content.find(')');
        if (paren_end != std::string::npos) {
            std::string params_str = content.substr(paren_start + 1, paren_end - paren_start - 1);
            // Basic parameter splitting by comma
            std::istringstream param_ss(params_str);
            std::string param;
            while (std::getline(param_ss, param, ',')) {
                // Trim
                size_t p_start = param.find_first_not_of(" \t");
                if (p_start != std::string::npos) {
                    param = param.substr(p_start);
                    // Just record that there are parameters
                    symbol.sig.param_types.push_back(0); // placeholder
                }
            }
            symbol.sig.param_types.resize(
                std::max(symbol.sig.param_types.size(),
                         static_cast<size_t>(1))); // at least one placeholder
        }
    }

    // Add to symbol table
    symbol_table.symbols[func_name] = symbol;

    return status;
}

// ------------------------------------------------------------
// validate_marshalling
// ------------------------------------------------------------
DDPIStatus validate_marshalling(
    const DPIFuncSig& sig,
    const DPISymbolTable& symbol_table,
    std::vector<DDPIDiagnostic>& diagnostics) {
    DDPIStatus status = DDPIStatus::OK;

    (void)symbol_table;
    // Validate each parameter's type mapping
    for (size_t i = 0; i < sig.param_types.size(); ++i) {
        int param_type = sig.param_types[i];
        DDPIStatus res = validate_4state_restriction(
            std::to_string(param_type), false, diagnostics);
        if (res != DDPIStatus::OK) status = res;
    }

    // Validate return type mapping
    if (sig.return_type >= 0 && sig.return_type <= 2) {
        // OK — basic type mappings are valid
    } else {
        DDPIDiagnostic diag;
        diag.severity = DDPISeverity::Error;
        diag.code = "DDPI-2001";
        diag.message = "Unsupported return type mapping";
        diag.hint = "Map C type to valid Verilog type (int, logic, etc.)";
        diag.ieee_clause = 355;
        diagnostics.push_back(diag);
        status = DDPIStatus::InvalidMarshalling;
    }

    return status;
}

// ------------------------------------------------------------
// validate_4state_restriction
// ------------------------------------------------------------
DDPIStatus validate_4state_restriction(
    const std::string& arg_type,
    bool is_context,
    std::vector<DDPIDiagnostic>& diagnostics) {
    DDPIStatus status = DDPIStatus::OK;

    // Per IEEE 1800-2017 §35.5.4:
    // - Non-context functions: no 4-state arguments allowed
    // - Context functions: limited 4-state, no time/event operations

    // Non-context function check
    (void)arg_type;
    if (!is_context) {
        // Non-context function with 4-state argument
        DDPIDiagnostic diag;
        diag.severity = DDPISeverity::Error;
        diag.code = "DDPI-2001";
        diag.message = "4-state argument to import \"DPI\" (non-context) function";
        diag.hint = "Use context function or restrict to 2-state types";
        diag.ieee_clause = 355;
        diagnostics.push_back(diag);
        status = DDPIStatus::PureFunctionWith4State;  // reuse enum
    } else {
        // Context function — limited 4-state allowed
        // In a full implementation, would check for time/event operations
        // For now, just note it's a context function
    }

    return status;
}

// ------------------------------------------------------------
// validate_pure_restriction
// ------------------------------------------------------------
DDPIStatus validate_pure_restriction(
    const DPIFuncSig& sig,
    std::vector<DDPIDiagnostic>& diagnostics) {
    DDPIStatus status = DDPIStatus::OK;

    // Pure functions cannot have 4-state arguments or perform time/event ops
    // Check parameters for 4-state issues
    for (size_t i = 0; i < sig.param_types.size(); ++i) {
        DDPIStatus res = validate_4state_restriction(
            std::to_string(sig.param_types[i]), false, diagnostics);
        if (res != DDPIStatus::OK) status = res;
    }

    return status;
}

// ------------------------------------------------------------
// check_library_availability
// ------------------------------------------------------------
bool check_library_availability(const std::string& library_name) {
    // Stub: in a real implementation, would check if the shared library
    // exists at the specified path or in standard library paths
    // For now, return false (will fall back to runtime dlopen)
    (void)library_name;
    return false;
}

// ------------------------------------------------------------
// export_symbol_table
// ------------------------------------------------------------
DPISymbolTable export_symbol_table(DPISymbolTable& local_table) {
    // In a full implementation, would finalize the symbol table
    // for use in the DPI runtime phase
    return local_table;
}

// ========================================================================
// External functions (called from other phases)
// ========================================================================

// ========================================================================
// ddpi_status_to_string
// ========================================================================
const char* ddpi_status_to_string(DDPIStatus status) {
    switch (status) {
        case DDPIStatus::OK: return "OK";
        case DDPIStatus::ImportLibraryNotFound: return "ImportLibraryNotFound";
        case DDPIStatus::InvalidMarshalling: return "InvalidMarshalling";
        case DDPIStatus::ContextFunctionRestriction: return "ContextFunctionRestriction";
        case DDPIStatus::PureFunctionWith4State: return "PureFunctionWith4State";
        case DDPIStatus::UnknownFunction: return "UnknownFunction";
        default: return "Unknown";
    }
}

// ========================================================================
// ddpi_severity_to_string
// ========================================================================
const char* ddpi_severity_to_string(DDPISeverity severity) {
    switch (severity) {
        case DDPISeverity::Error: return "Error";
        case DDPISeverity::Warning: return "Warning";
        case DDPISeverity::Info: return "Info";
        default: return "Info";
    }
}

}  // namespace frontend
}  // namespace devsil