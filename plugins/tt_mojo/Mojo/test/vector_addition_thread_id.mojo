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
# RUN: env TT_MOJO_DUMP_DIR=%t.kernels %mojo-build --target-accelerator=tt:blackhole %s -o %t
# RUN: %t | FileCheck %s
# RUN: FileCheck %s --check-prefix=MATH < %t.kernels/compute.cpp
# MATH: add_binary_tile(0, 1, 0)

from std.compile import compile_info
from std.sys import CompilationTarget

from max._plugin.tt_mojo_accel.targets import tt_mojo_PLUGINS
from max.gpu import global_idx

comptime TT = CompilationTarget[
    _mlir_value=__mlir_attr[
        `#kgen.target<triple = "tensix64-tt-unknown-elf", `,
        `arch = "blackhole", features = "", data_layout = "", `,
        `index_bit_width = 64, simd_bit_width = 64, `,
        `stdlib_plugin = "tt_mojo", opaque_plugin = `,
        tt_mojo_PLUGINS,
        `> : !kgen.target`,
    ]
]()

comptime Ptr = Pointer[Float32, MutUnsafeUntrackedOrigin]


# CHECK-LABEL: spir_kernel void @
# CHECK-DAG: call i32 @tt_thread_idx_x()
# CHECK-DAG: call i32 @tt_block_idx_x()
# CHECK-DAG: call i32 @tt_block_dim_x()
# CHECK: [[BASE:%[0-9]+]] = mul {{.*}}i64
# CHECK: [[IDX:%[0-9]+]] = add {{.*}}i64 [[BASE]],
# CHECK-DAG: getelementptr {{.*}}i64 [[IDX]]
# CHECK-DAG: [[IN_RANGE:%[0-9]+]] = icmp slt i64 [[IDX]],
# CHECK: br i1 [[IN_RANGE]],
# CHECK: fadd {{.*}}float
# CHECK: store float
def vector_add(a: Ptr, b: Ptr, c: Ptr, n: Int32):
    var i = global_idx.x
    if i < Int(n):
        c.unsafe_offset(i)[] = a.unsafe_offset(i)[] + b.unsafe_offset(i)[]


def main():
    var obj = compile_info[vector_add, emission_kind=.object, target=TT]()
    print(obj.function_name)
    print(compile_info[vector_add, emission_kind=.llvm, target=TT]().asm)
