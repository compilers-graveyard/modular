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
"""Tests that tt_mojo targets select the tt_mojo MAX plugin."""

from std.testing import TestSuite

from max._plugin import MaxPluginForTarget
from max._plugin.tt_mojo_accel import TTMojoMaxPluginHooks
from max._plugin.tt_mojo_accel.targets import TTMOJO_ISA


def test_tt_mojoisa_selects_tt_mojo_max_plugin() raises:
    comptime target = TTMOJO_ISA
    comptime assert MaxPluginForTarget[target] == TTMojoMaxPluginHooks


def main() raises:
    TestSuite.discover_tests[__functions_in_module()]().run()
