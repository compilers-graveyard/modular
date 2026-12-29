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

# RUN: %mojo-build --target-accelerator=tt:blackhole %s -o %t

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


def vector_add(a: Ptr, b: Ptr, c: Ptr, n: Int32):
    # Exercise the loop form without global_idx.
    for i in range(Int(n)):
        c.unsafe_offset(i)[] = a.unsafe_offset(i)[] + b.unsafe_offset(i)[]


def main():
    var obj = compile_info[vector_add, emission_kind=.object, target=TT]()
    print(obj.function_name)
