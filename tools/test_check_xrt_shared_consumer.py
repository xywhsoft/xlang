"""Test source relocation for the shared XRT consumer."""

import unittest

from check_xrt_shared_consumer import shared_entry


class SharedEntryTests(unittest.TestCase):
    def test_plain_contract(self):
        self.assertEqual(shared_entry("func main(...) as int\n    return 0\nend\n"),
                         'export "exercise_xrt" func exercise() as c_int\n    return c_int(0)\nend\n')

    def test_preserve_local_helpers_and_calls(self):
        helpers = "func exercise()\nend\nfunc exercise1()\nend\n"
        calls = "\n    exercise()\n    exercise1()\n"
        source = helpers + "func main(...) as int" + calls + "    return 0\nend\n"
        self.assertEqual(shared_entry(source), helpers + 'export "exercise_xrt" func exercise2() as c_int'
                         + calls + "    return c_int(0)\nend\n")

    def test_reject_ambiguous_entry(self):
        with self.assertRaises(ValueError):
            shared_entry("func main(...) as int\n    return 0\nend\n" * 2)


if __name__ == "__main__":
    unittest.main()
