#include "database_safety.h"
#include <iostream>

int main() {
    using namespace tpcesimbuild;
    int failures = 0;
    const auto check = [&failures](bool passed, const char* message) {
        if (!passed) {
            std::cerr << message << '\n';
            ++failures;
        }
    };
    check(validateDatabaseContents(false, false, false, false).empty(), "New databases must be allowed");
    check(!validateDatabaseContents(true, false, false, false).empty(), "Existing databases must be refused by default");
    check(validateDatabaseContents(true, true, true, false).empty(), "Explicit -drop must allow recreation");
    check(validateDatabaseContents(true, false, false, true).empty(), "Empty existing databases must be allowed");
    check(!validateDatabaseContents(true, true, false, true).empty(), "Nonempty databases must be refused");
    check(!validateDatabaseContents(false, false, false, true).empty(), "Missing existing databases must be refused");
    check(!validateBuildTarget("fixture", true, true).empty(), "Conflicting modes must be refused");
    for (const auto& name : {"master", "MODEL", "MsDb", "tempdb", "master ", "mssqlsystemresource"}) {
        check(!validateBuildTarget(name, true, false).empty(), "System databases must be refused");
    }
    for (const auto& name : {"", " ", "name'quote", "name;Database=master", "name\nGO", "name]suffix"}) {
        check(!validateBuildTarget(name, false, true).empty(), "Unsafe database names must be refused");
    }
    check(validateBuildTarget("tpce_private-fixture", false, false).empty(), "Ordinary fixture names must be allowed");
    return failures == 0 ? 0 : 1;
}
