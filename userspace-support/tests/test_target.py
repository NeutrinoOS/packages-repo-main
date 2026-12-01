"""Check target selection without building or mutating package outputs."""
from pathlib import Path
import os
import subprocess
import unittest

SUPPORT = Path(__file__).resolve().parents[1]


class TargetTests(unittest.TestCase):
    def config(self, *args):
        env = os.environ.copy()
        for key in ('MAKEFLAGS', 'MFLAGS', 'MAKEOVERRIDES', 'ARCH', 'CC', 'CXX',
                    'BUILD_DIR', 'OUT_DIR'):
            env.pop(key, None)
        recipe = f'''include {SUPPORT}/target.mk
.PHONY: show
show:
\t@echo '$(ARCH)|$(CC)|$(CXX)|$(BUILD_DIR)|$(OUT_DIR)|$(LIBNET_LIBRARY)|$(BEARSSL_LIBRARY)|$(PACKAGE_ARCH_FLAGS)|$(PACKAGE_LINK_FLAGS)'
'''
        return subprocess.run(['make', '--no-print-directory', '-f', '-', 'show', *args],
                              input=recipe, text=True, env=env, capture_output=True)

    def test_targets(self):
        arm = self.config('ARCH=aarch64')
        self.assertEqual(arm.returncode, 0, arm.stderr)
        self.assertIn('aarch64-linux-gnu-gcc|aarch64-linux-gnu-g++', arm.stdout)
        self.assertIn('build-aarch64|out-aarch64', arm.stdout)
        self.assertIn('../libnet/out-aarch64/library/', arm.stdout)
        self.assertNotIn('-m64', arm.stdout)
        x86 = self.config('ARCH=x86_64')
        self.assertEqual(x86.returncode, 0, x86.stderr)
        self.assertIn('|build|out|../libnet/library/', x86.stdout)
        self.assertIn('-m64', x86.stdout)

    def test_overrides_do_not_change_dependency_architecture(self):
        result = self.config('ARCH=aarch64', 'CC=custom-cc', 'CXX=custom-cxx',
                             'BUILD_DIR=custom-build', 'OUT_DIR=custom-output')
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertIn('custom-cc|custom-cxx|custom-build|custom-output', result.stdout)
        self.assertIn('../bearssl/out-aarch64/library/', result.stdout)

    def test_unsupported_architecture_fails(self):
        result = self.config('ARCH=invalid')
        self.assertNotEqual(result.returncode, 0)
        self.assertIn('Unsupported package ARCH', result.stderr)


if __name__ == '__main__':
    unittest.main()
