// Debug tool to understand why analyzedScope is null
#include "../src/runtime/engine.h"
#include "../src/frontend/adapter.h"
#include "../src/core/ir.h"
#include <slang/driver/Driver.h>
#include <slang/ast/Compilation.h>
#include <slang/ast/Symbol.h>
#include <slang/analysis/AnalysisManager.h>
#include <iostream>

using devsil::frontend::create_adapter;

int main(int argc, char* argv[]) {
    slang::driver::Driver driver;
    driver.addStandardArgs();

    std::string argstr = "tests/specimens/always_comb_block.sv";
    slang::CommandLine::ParseOptions po;
    po.ignoreProgramName = true;
    
    std::cout << "parseCommandLine result: " << driver.parseCommandLine(argstr, po) << "\n";
    std::cout << "processOptions result: " << driver.processOptions() << "\n";
    std::cout << "parseAllSources result: " << driver.parseAllSources() << "\n";
    
    auto compilation = driver.createCompilation();
    std::cout << "compilation: " << (compilation ? "not null" : "null") << "\n";
    
    std::cout << "runFullCompilation result: " << driver.runFullCompilation() << "\n";
    
    auto diags = compilation->getAllDiagnostics();
    std::cout << "Diagnostics (" << diags.size() << "):\n";
    for (const auto& d : diags) {
        std::cout << "  file: " << d.location.filePath.toString() 
                  << " line: " << d.location.line << " col: " << d.location.column
                  << ": " << d.message << "\n";
    }
    
    compilation->freeze();
    
    slang::analysis::AnalysisManager analysisManager;
    analysisManager.analyze(*compilation);
    
    auto& root = compilation->getRoot();
    std::cout << "root.topInstances.size(): " << root.topInstances.size() << "\n";
    for (size_t i = 0; i < root.topInstances.size(); ++i) {
        std::cout << "  topInstance[" << i << "]: " << (root.topInstances[i] ? "not null" : "null") << "\n";
        if (root.topInstances[i]) {
            std::cout << "    name: " << root.topInstances[i]->getDefinition().name << "\n";
            std::cout << "    body: " << (root.topInstances[i]->body ? "not null" : "null") << "\n";
        }
    }
    
    const slang::analysis::AnalyzedScope* analyzedScope = nullptr;
    if (root.topInstances.size() == 1 && root.topInstances[0]) {
        analyzedScope = analysisManager.getAnalyzedScope(root.topInstances[0]->body);
        std::cout << "analyzedScope: " << (analyzedScope ? "not null" : "null") << "\n";
        if (analyzedScope) {
            std::cout << "analyzedScope->procedures.size(): " << analyzedScope->procedures.size() << "\n";
        }
    }
    
    return 0;
}
