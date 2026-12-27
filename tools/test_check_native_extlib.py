import unittest
from threading import Event

from check_native_extlib import qualify_parallel


class NativeQualificationTests(unittest.TestCase):
    def test_results_follow_suite_order(self):
        second = Event()

        def run(item):
            key, value = item
            if key == 'a':
                self.assertTrue(second.wait(5))
            if key == 'b':
                second.set()
            return key, value * 2

        self.assertEqual(qualify_parallel(run, {'a': 1, 'b': 2, 'c': 3}, 2),
                         [('a', 2), ('b', 4), ('c', 6)])

    def test_single_failure_keeps_exception(self):
        failure = ValueError('test fixture rejected')

        def run(item):
            if item[0] == 'a':
                raise failure

        with self.assertRaises(ValueError) as error:
            qualify_parallel(run, {'a': 1, 'b': 2}, 2)
        self.assertIs(error.exception, failure)

    def test_multiple_failures_include_case_names_and_first_cause(self):
        cases = {'test/second.xl': ValueError('first failure'),
                 'examples/success.xl': None,
                 'test/first.xl': RuntimeError('second failure')}

        def run(item):
            if item[1] is not None:
                raise item[1]

        with self.assertRaises(RuntimeError) as error:
            qualify_parallel(run, cases, 2)
        self.assertEqual(str(error.exception), '2 failed programs: test/second.xl, test/first.xl')
        self.assertIs(error.exception.__cause__, cases['test/second.xl'])


if __name__ == '__main__':
    unittest.main()
