# ===----------------------------------------------------------------------=== #
# Copyright (c) 2026, Modular Inc. All rights reserved.
#
# Licensed under the MAX License:
# https://modular.com/legal/max-license
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
# ===----------------------------------------------------------------------=== #
"""Tests that tt_mojo targets select the tt_mojo stdlib plugin."""

from std.sys.info import stdlib_plugin
from std.testing import TestSuite, assert_equal

from max._plugin.tt_mojo_accel import (
    TTMojoStdPlugin,
    TTMojoStdPluginHooks,
)
from max._plugin.tt_mojo_accel.targets import TTMOJO_ISA


def test_tt_mojoisa_names_tt_mojo_std_plugin() raises:
    assert_equal(
        stdlib_plugin[TTMOJO_ISA._mlir_value](),
        StringLiteral[TTMojoStdPlugin.name]().as_string_slice(),
    )


def test_tt_mojoisa_selects_tt_mojo_std_plugin_hooks() raises:
    comptime target = TTMOJO_ISA
    comptime assert target.stdlib_plugin == TTMojoStdPluginHooks[target]


def main() raises:
    TestSuite.discover_tests[__functions_in_module()]().run()
