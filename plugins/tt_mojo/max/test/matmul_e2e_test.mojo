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

from std.memory import Pointer
from std.testing import assert_equal

from max.gpu import global_idx
from tt_test import run


def matmul(
    a: Pointer[Float32, ImmAnyOrigin],
    b: Pointer[Float32, ImmAnyOrigin],
    result: Pointer[Float32, MutAnyOrigin],
    n: Int,
):
    var tid = global_idx.x
    if tid >= n:
        return
    # The low five bits select the column within a 32-element row.
    var row_start = tid & ~31
    var col = tid & 31
    var acc = Float32(0)
    for k in range(32):
        acc += a.unsafe_offset(row_start + k)[] * b.unsafe_offset(k * 32 + col)[]
    result.unsafe_offset(tid)[] = acc


def main() raises:
    comptime length = 1024
    var a = List(length=length, fill=Float32(0))
    var b = List(length=length, fill=Float32(0))
    for i in range(length):
        a[i] = Float32((i * 3 + i // 7) % 11 - 5)
        b[i] = Float32((i * 5 + i // 13) % 9 - 4)

    var result = run[type_of(matmul), matmul](a, "matmul", b)
    for row in range(32):
        for col in range(32):
            var expected = Float32(0)
            for k in range(32):
                expected += a[row * 32 + k] * b[k * 32 + col]
            assert_equal(result[row * 32 + col], expected)
    print("matmul passed for", length, "elements")
