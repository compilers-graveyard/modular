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
# An empty kernel must never silently compile to a vector operation.
# RUN: not %mojo-build --emit=llvm %s -o %t 2>&1 | FileCheck %s
# CHECK: Unsupported on TT: expected one or two inputs, an output and n

from std.compile import compile_info
from std.sys import CompilationTarget

comptime TT = CompilationTarget[
    _mlir_value=__mlir_attr[
        `#kgen.target<triple = "tensix64-tt-unknown-elf", `,
        `arch = "blackhole", features = "", data_layout = "", `,
        `index_bit_width = 64, simd_bit_width = 64> : !kgen.target`,
    ]
]()


def kernel():
    pass


def main():
    print(compile_info[kernel, emission_kind=.object, target=TT]().asm)
