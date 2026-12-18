"""How many tests a test file holds, without running any (tools\\run_tests.ps1 counts every test's total before a run):
  python -I tools/count_tests.py <test file.py>                          the unittest cases its module defines
  python -I tools/count_tests.py --table <test file.cpp> [--plus n]      the entries of its "tests[] = {...};" table, n more
    (tests/tunnel/test_core.cpp: one "ok" / "FAILED" line per entry; --plus for the other programs of the same test)"""
import importlib.util, os, re, sys, unittest

if sys.argv[1] == "--table":
    text = open(sys.argv[2], encoding="utf-8").read()
    table = re.search(r"tests\[\]\s*=\s*\{(.*?)\};", text, re.S)
    plus = int(sys.argv[sys.argv.index("--plus") + 1]) if "--plus" in sys.argv else 0
    print(len(re.findall(r'\{"', table.group(1))) + plus)
    sys.exit(0)

path = os.path.abspath(sys.argv[1])
sys.path.insert(0, os.path.dirname(path))
sys.argv = [path]   # (a test file may read its own arguments when it is loaded)
spec = importlib.util.spec_from_file_location("counted_tests", path)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)
print(unittest.defaultTestLoader.loadTestsFromModule(module).countTestCases())
