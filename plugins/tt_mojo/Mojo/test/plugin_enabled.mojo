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
#
# The output is argument 0 and subtraction reads the inputs in reverse order.
# RUN: env TT_MOJO_DUMP_DIR=%t.kernels %mojo-build --target-accelerator=tt:blackhole %s -o %t 2>&1 | FileCheck %s
# RUN: FileCheck %s --check-prefix=READ < %t.kernels/reader.cpp
# RUN: FileCheck %s --check-prefix=MATH < %t.kernels/compute.cpp
# RUN: FileCheck %s --check-prefix=WRITE < %t.kernels/writer.cpp
# CHECK: TT Mojo Plugin enabled
# READ: get_arg_val<uint32_t>(1)
# READ: get_arg_val<uint32_t>(2)
# MATH: sub_binary_tile(1, 0, 0)
# WRITE: get_arg_val<uint32_t>(0)

from std.compile import compile_info
from std.sys import CompilationTarget

comptime TT = CompilationTarget[
    _mlir_value=__mlir_attr[
        `#kgen.target<triple = "tensix64-tt-unknown-elf", `,
        `arch = "blackhole", features = "", data_layout = "", `,
        `index_bit_width = 64, simd_bit_width = 64> : !kgen.target`,
    ]
]()


comptime Ptr = Pointer[Float32, MutUnsafeUntrackedOrigin]


def kernel(result: Ptr, a: Ptr, b: Ptr, n: Int32):
    for i in range(Int(n)):
        result.unsafe_offset(i)[] = b.unsafe_offset(i)[] - a.unsafe_offset(i)[]


def main():
    print(compile_info[kernel, emission_kind=.object, target=TT]().function_name)
