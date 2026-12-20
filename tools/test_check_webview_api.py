"""Exercise the WebView binding audit without a GUI or SDK."""
from pathlib import Path
import re
import unittest

if __package__:
    from . import check_webview_api as api
else:
    import check_webview_api as api


ROOT = Path(__file__).resolve().parents[1] / 'lib/bindings/webview'


class WebViewRoutesTest(unittest.TestCase):
    def setUp(self):
        self.source = (ROOT / 'src/webview.xl').read_text(encoding='utf-8')
        self.runtime = {'webview_' + name for name in api.SIGNATURES}
        self.imports = set(self.runtime)
        self.bridge = set(re.findall(r'extern "(xl_webview_\w+)"', self.source))
        self.bridge.add('xl_webview_return')
        self.cases = {'test/integration.xl', 'test/status.xl'}

    def check(self):
        return api.routes(ROOT, self.source, self.cases, self.imports, self.runtime, self.bridge)

    def test_reply_uses_managed_queue(self):
        routes = self.check()
        self.assertEqual(set(routes), self.runtime)
        reply = routes['webview_return']
        self.assertEqual(reply['bridge'], 'xl_webview_session_return')
        self.assertEqual(reply['nativeWrapper'], 'xl_webview_return')

    def test_export_alone_does_not_prove_import(self):
        self.imports.remove('webview_bind')
        with self.assertRaisesRegex(ValueError, 'import'):
            self.check()

    def test_native_and_managed_reply_are_both_required(self):
        for name in ('xl_webview_return', 'xl_webview_session_return'):
            with self.subTest(name=name):
                self.bridge.remove(name)
                with self.assertRaises(ValueError):
                    self.check()
                self.bridge.add(name)

    def test_use_in_another_method_or_comment_does_not_count(self):
        self.source = self.source.replace('return _url(nativeWindowHandle, url)',
                                          'return 0 // _url(nativeWindowHandle, url)')
        with self.assertRaisesRegex(ValueError, 'xl_webview_url'):
            self.check()

    def test_missing_qualification(self):
        self.cases.remove('test/status.xl')
        with self.assertRaisesRegex(ValueError, 'test/status.xl'):
            self.check()


if __name__ == '__main__':
    unittest.main()
