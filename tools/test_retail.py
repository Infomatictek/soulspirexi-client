from pathlib import Path
import unittest
from unittest.mock import patch
import retail_audit as qa


class RetailTests(unittest.TestCase):
    def setUp(self):
        self.profile = qa.CONFIG['profiles'][1]
        self.head = ['VanaCore.Core v0.9.57 loaded into process 8',
                     'Signatures: FFXiMain.dll is retail (header 6B113B4B, image C17000)',
                     'Soulspire: loaded 66 Soul identities from test (hash=abc)',
                     'Soulspire: retail adapter dec26 (offline validation)']
        self.hooks = [f'Soulspire hook [{name}] (test): OK' for name in qa.CONFIG['features']]
        self.end = ['Soulspire: VanaCore-native hooks ready (40/40 active, caps=0x3F7FFF)']

    def audit(self, lines, known=True):
        with patch.object(qa,'identify',return_value=(self.profile,self.profile if known else None)), \
             patch.object(qa,'text_section'), patch.object(qa,'static_checks',return_value=[]):
            return qa.report(b'', ['date time [8] '+s for s in lines], registry='abc')

    def test_scan_precedes_shared_prologue_detours(self):
        core = Path(__file__).resolve().parents[1] / 'src/core'
        overlay = (core / 'overlay.cpp').read_text(encoding='utf8')
        scan = overlay.index('soulspire::hooks::install_if_ready();')
        for owner in ('chatfont', 'buttons'):
            self.assertLess(scan, overlay.index(owner + '::on_frame();'))
        self.assertGreater(overlay.index('soulspire::on_frame();'), overlay.index('buttons::on_frame();'))

    def test_historical_regression(self):
        hooks = [h for h in self.hooks if '[bow_visibility]' not in h and '[equipment_scroll_list]' not in h and '[confirm_equipment_eligibility]' not in h and not any('['+k+']' in h for k,v in qa.CONFIG['layout'].items() if 'callee' in v)]
        result = self.audit(self.head+hooks+['Soulspire: VanaCore-native hooks ready (30/30 active, caps=0x3F7FFD)'])
        self.assertEqual((30,40,'0x2'),(result['active'],result['required'],result['missingCapabilities']))
        self.assertFalse(result['startupPassed'])

    def test_startup_is_not_certification(self):
        r = self.audit(self.head+self.hooks+self.end)
        self.assertTrue(r['startupPassed'])
        self.assertFalse(r['releaseReady'])
        self.assertEqual('UNVERIFIED',r['gameplay'])

    def test_each_commands_menu_hook_is_required(self):
        menu = [line for line in self.hooks if '[menuwind_' in line]
        self.assertEqual(4, len(menu))
        for missing in menu:
            with self.subTest(missing=missing):
                lines = [line for line in self.hooks if line != missing]
                self.assertFalse(self.audit(self.head + lines + self.end)['startupPassed'])

    def test_equipment_list_and_confirmation_are_required(self):
        for name in ('bow_visibility', 'equipment_scroll_list', 'confirm_equipment_eligibility'):
            with self.subTest(name=name):
                hooks = [line for line in self.hooks if f'[{name}]' not in line]
                report = self.audit(self.head + hooks + self.end)
                self.assertIn('missing ' + name, report['issues'])
                self.assertFalse(report['startupPassed'])

    def test_failed_menu_hook_and_missing_capability(self):
        hooks = [h.replace('OK', 'FAIL') if '[menuwind_key_item]' in h else h for h in self.hooks]
        summary = self.end[0].replace('40/40', '39/39').replace('3F7FFF', '3E7FFF')
        result = self.audit(self.head + hooks + [summary])
        self.assertFalse(result['startupPassed'])
        self.assertEqual('0x10000', result['missingCapabilities'])
        self.assertFalse(self.audit(self.head + self.hooks + [self.end[0].replace('3F7FFF', '3E7FFF')])['startupPassed'])

    def test_negative(self):
        good = self.head+self.hooks+self.end
        for case in [good[:-1],good+self.head,good+['CRASH: the game crashed'],
                     good+self.hooks[:1],self.head+self.hooks[1:]+self.end,
                     good[:-1]+[good[-1].replace('7FFF','7FFD')],
                     [line.replace('OK','FAIL') for line in good]]:
            self.assertFalse(self.audit(case)['startupPassed'])
        self.assertFalse(self.audit(good,False)['startupPassed'])
        self.assertFalse(qa.report(b'bad',[])['offline'])


if __name__ == '__main__':
    unittest.main()
