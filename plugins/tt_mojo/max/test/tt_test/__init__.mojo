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

from std.memory import ImmOpaquePointer
from std.os import getenv, makedirs
from std.os.path import dirname, realpath
from std.sys import size_of
from std.testing import assert_equal

from max._driver import Driver
from max._driver.max_license.device_context_dispatch.device_context import (
    _plugin_spec_entry,
)
from max._driver.max_license.hal.kernel_args import UntypedKernelArgsSpan


def run[
    fn_type: TrivialRegisterPassable, kernel: fn_type
](
    in0_host: List[Float32], name: String, in1_host: List[Float32] = List[Float32]()
) raises -> List[Float32]:
    comptime length = 1024
    assert_equal(len(in0_host), length)
    var binary = len(in1_host) != 0
    if binary:
        assert_equal(len(in1_host), length)
    var driver = Driver.create(_plugin_spec_entry("tt_mojo"))
    var device = driver[].get_device[0]()
    var ctx = device[].get_context()
    var (bundle, info) = ctx[].compile[fn_type, kernel]()
    var func = ctx[].load_function(bundle, info.function_name)
    comptime buf_size = length * size_of[Float32]()

    var in0_dev = ctx[].alloc_sync(UInt64(buf_size))
    var in1_dev = ctx[].alloc_sync(UInt64(buf_size if binary else 0))
    var out_dev = ctx[].alloc_sync(UInt64(buf_size))

    var queue = ctx[].create_queue()

    var out_host = List(length=length, fill=Float32(0.0))

    queue.copy_to_device(
        in0_dev.view(), in0_host.unsafe_ptr().unsafe_bitcast[UInt8]()
    )
    if binary:
        queue.copy_to_device(
            in1_dev.view(), in1_host.unsafe_ptr().unsafe_bitcast[UInt8]()
        )
    queue.synchronize()

    var in0_ptr = ctx[].memory_get_address(in0_dev)
    var in1_ptr = UInt64(0)
    if binary:
        in1_ptr = ctx[].memory_get_address(in1_dev)
    var out_ptr = ctx[].memory_get_address(out_dev)
    var length_val = Int(length)

    var args: List[
        ImmOpaquePointer[
            ImmOrigin(origin_of(in0_ptr, in1_ptr, out_ptr, length_val))
        ]
    ] = [
        ImmPointer(to=in0_ptr).unsafe_bitcast[NoneType](),
    ]
    if binary:
        args.append(ImmPointer(to=in1_ptr).unsafe_bitcast[NoneType]())
    args.append(ImmPointer(to=out_ptr).unsafe_bitcast[NoneType]())
    args.append(ImmPointer(to=length_val).unsafe_bitcast[NoneType]())
    var arg_sizes = List(length=len(args), fill=UInt64(size_of[UInt64]()))
    arg_sizes[len(args) - 1] = UInt64(size_of[Int]())

    comptime block_dim = UInt32(256)
    comptime grid_dim = UInt32(length // Int(block_dim))

    queue.execute_raw_grid_block(
        func,
        grid=(grid_dim, UInt32(1), UInt32(1)),
        block=(block_dim, UInt32(1), UInt32(1)),
        args=UntypedKernelArgsSpan(
            args.unsafe_ptr(), arg_sizes.unsafe_ptr(), UInt32(len(args))
        ),
    )

    queue.copy_from_device(
        out_host.unsafe_ptr().unsafe_bitcast[UInt8](),
        out_dev.view(),
    )
    queue.synchronize()

    var readback = Span(
        unsafe_ptr=out_host.unsafe_ptr().unsafe_bitcast[Byte](),
        length=buf_size,
    )
    var outputs = getenv("TEST_UNDECLARED_OUTPUTS_DIR")
    if outputs:
        with open(String(outputs, "/", name, ".f32"), "w") as output:
            output.write_bytes(readback)

    var source = getenv("TT_MOJO_TEST_SOURCE")
    if source:
        var root = dirname(dirname(dirname(realpath(String(source)))))
        var dest = String(root, "/build/", name)
        makedirs(dest, exist_ok=True)
        # The in-memory TT bundle has a header/name followed by three sources.
        var fields = info.asm.split("\x00")
        with open(String(dest, "/reader.cpp"), "w") as reader:
            reader.write(fields[1])
        with open(String(dest, "/compute.cpp"), "w") as compute:
            compute.write(fields[2])
        with open(String(dest, "/writer.cpp"), "w") as writer:
            writer.write(fields[3])
        with open(String(dest, "/", name, ".f32"), "w") as output:
            output.write_bytes(readback)
        print("Artifacts:", dest)

    ctx[].unload_function(func)
    _ = bundle^
    _ = info
    ctx[].free_sync(out_dev^)
    ctx[].free_sync(in1_dev^)
    ctx[].free_sync(in0_dev^)
    return out_host^
