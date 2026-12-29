"""Exercise the source inventory without compiling the full YAML suite."""
import unittest

from check_yaml_extlib import check_allocator_calls


class AllocatorCallsTest(unittest.TestCase):
    def setUp(self):
        self.functions = [f'fy_allocator_op{i}' for i in range(23)]
        alignment = [f'fy_align_op{i}' for i in range(6)]
        self.allocators = '\n'.join(f'{name}(void);' for name in self.functions)
        self.alignment = '\n'.join(f'static inline int {name}(void);' for name in alignment)
        self.atomics = '#define fy_atomic_load(_ptr) atomic_load((_ptr))'
        calls = self.functions + alignment + ['fy_allocator_create_internal', 'fy_allocator_get_info']
        self.arena = '\n'.join(f'{name}();' for name in calls)

    def inventory(self):
        return check_allocator_calls(self.allocators, self.alignment, self.atomics, self.arena)

    def test_mapped_trim_macro_is_reported_separately(self):
        self.assertEqual(self.inventory()['allocator_atomic_macros'], [])
        self.arena += '\n#ifdef _WIN32\nfy_atomic_load(&tag->arenas); fy_atomic_load(&a->next);\n#endif'
        report = self.inventory()
        self.assertEqual(report['allocator_atomic_macros'], ['fy_atomic_load'])
        self.assertEqual(report['allocator_header_calls'], sorted(self.functions))
        self.assertEqual(len(report['alignment_header_calls']), 6)

    def test_macro_needs_a_definition(self):
        self.atomics = '/* fy_atomic_load(value) */\n#define fy_atomic_load_other(x) (x)'
        self.arena += '\nfy_atomic_load(&a->next);'
        with self.assertRaisesRegex(ValueError, 'Missing fy_atomic_load'):
            self.inventory()

    def test_still_detects_missing_function(self):
        self.arena = self.arena.replace('fy_allocator_op3();', 'fy_atomic_load(&a->next);')
        with self.assertRaisesRegex(ValueError, 'Allocator API mismatch.*fy_allocator_op3'):
            self.inventory()

    def test_unreviewed_atomic_call_is_rejected(self):
        self.arena += '\nfy_atomic_store(&a->next, 1);'
        with self.assertRaisesRegex(ValueError, 'Allocator API mismatch.*fy_atomic_store'):
            self.inventory()


if __name__ == '__main__':
    unittest.main()
