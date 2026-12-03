#pragma once
// ---------------------------------------------------------------------------
// A tiny self-contained unit-test framework (no GoogleTest download needed,
// so tests build the same way on Windows and Linux).
//
//   TEST(name) { CHECK(cond); CHECK_EQ(a, b); CHECK_NEAR(a, b, eps); CHECK_THROWS(expr); }
//   int main() { return sap_test::runAll(); }
// ---------------------------------------------------------------------------
#include <cmath>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace sap_test {

struct TestCase {
    std::string name;
    std::function<void()> fn;
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
inline int& failures() {
    static int f = 0;
    return f;
}

struct Registrar {
    Registrar(const std::string& n, std::function<void()> f) { registry().push_back({n, std::move(f)}); }
};

inline void reportFailure(const char* file, int line, const std::string& msg) {
    ++failures();
    std::cerr << "    FAIL " << file << ":" << line << "  " << msg << '\n';
}

inline int runAll() {
    int failedTests = 0;
    for (auto& t : registry()) {
        int before = failures();
        try {
            t.fn();
        } catch (const std::exception& e) {
            reportFailure("<exception>", 0, std::string("uncaught exception: ") + e.what());
        }
        bool ok = failures() == before;
        if (!ok) ++failedTests;
        std::cout << (ok ? "[ PASS ] " : "[ FAIL ] ") << t.name << '\n';
    }
    std::cout << "\n" << (registry().size() - failedTests) << "/" << registry().size() << " tests passed\n";
    return failedTests == 0 ? 0 : 1;
}

}  // namespace sap_test

#define SAP_CAT2(a, b) a##b
#define SAP_CAT(a, b) SAP_CAT2(a, b)

#define TEST(name)                                                                 \
    static void name();                                                            \
    static sap_test::Registrar SAP_CAT(reg_, name)(#name, name);                   \
    static void name()

#define CHECK(cond) \
    do { if (!(cond)) sap_test::reportFailure(__FILE__, __LINE__, "CHECK(" #cond ")"); } while (0)

#define CHECK_EQ(a, b)                                                                   \
    do {                                                                                 \
        auto _va = (a); auto _vb = (b);                                                  \
        if (!(_va == _vb)) {                                                             \
            std::ostringstream _os; _os << "CHECK_EQ(" #a ", " #b ")  got " << _va << " vs " << _vb; \
            sap_test::reportFailure(__FILE__, __LINE__, _os.str());                      \
        }                                                                                \
    } while (0)

#define CHECK_NEAR(a, b, eps)                                                            \
    do {                                                                                 \
        double _va = (a), _vb = (b);                                                     \
        if (std::fabs(_va - _vb) > (eps)) {                                              \
            std::ostringstream _os; _os << "CHECK_NEAR(" #a ", " #b ")  got " << _va << " vs " << _vb; \
            sap_test::reportFailure(__FILE__, __LINE__, _os.str());                      \
        }                                                                                \
    } while (0)

#define CHECK_THROWS(expr)                                                               \
    do {                                                                                 \
        bool _thrown = false;                                                            \
        try { (void)(expr); } catch (...) { _thrown = true; }                            \
        if (!_thrown) sap_test::reportFailure(__FILE__, __LINE__, "expected exception: " #expr); \
    } while (0)
