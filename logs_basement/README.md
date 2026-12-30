# AXI3 sanity artifacts

The `AXI3 Sanity Sandbox` GitHub Actions workflow writes its build log,
dependency log, run metadata, and any generated VCD/coverage reports to
`logs_basement/axi3_sanity/`, then uploads that directory as a downloadable
workflow artifact (including when the build or test fails).

The current example checks DevSil's emitted artifacts. Its source-level UVM
covergroups are not sampled by the native runtime, so the generated code
coverage report is not a functional-coverage score.
