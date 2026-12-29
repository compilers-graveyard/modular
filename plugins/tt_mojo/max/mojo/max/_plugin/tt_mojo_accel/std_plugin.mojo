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
"""Defines the stdlib plugin for the tt_mojo accelerator."""

from std._gpu.primitives.id import _GPUIdPluginHookFnType
from std._plugin._trait import PluginHooks, StdPlugin, TargetDeviceKind
from std.collections import OptionalReg
from std.collections.string.string_span import _get_kgen_string, get_static_string
from std.ffi import external_call
from std.sys.info import CompilationTarget


struct TTMojoStdPlugin(StdPlugin):
    """Identifies tt_mojo accelerator targets to the plugin selectors.

    The tt_mojo target carries this plugin in its `opaque_plugin` payload, which
    `CompilationTarget.stdlib_plugin` reads. The target's `stdlib_plugin`
    string equals `name` by convention.
    """

    comptime name: __mlir_type.`!kgen.string` = _get_kgen_string["tt_mojo"]()
    comptime HookFor[target: CompilationTarget] = TTMojoStdPluginHooks[target]


@inline(.always)
def _tt_read_x[name: StaticString]() -> Int:
    # Keep each coordinate symbolic in the device IR until TT lowering.
    return Int(external_call[get_static_string["tt_", name, "_x"](), UInt32]())


def _tt_gpu_id_fn[
    name: StaticString, dim: StaticString
]() -> OptionalReg[_GPUIdPluginHookFnType]:
    comptime if dim == "x" and (
        name == "thread_idx" or name == "block_idx" or name == "block_dim"
    ):
        return comptime (OptionalReg[_GPUIdPluginHookFnType](_tt_read_x[name]))
    else:
        return None


struct TTMojoStdPluginHooks[target: CompilationTarget](PluginHooks):
    comptime device_kind = TargetDeviceKind.other("tt_mojo", True)
    comptime gpu_id_fn[name: StaticString, dim: StaticString]: OptionalReg[
        _GPUIdPluginHookFnType
    ] = _tt_gpu_id_fn[name, dim]()
