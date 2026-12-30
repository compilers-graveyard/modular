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


def fused(
    a: Pointer[Float32, ImmAnyOrigin],
    b: Pointer[Float32, ImmAnyOrigin],
    result: Pointer[Float32, MutAnyOrigin],
    n: Int,
):
    var i = global_idx.x
    if i >= n:
        return
    var x = a.unsafe_offset(i)[]
    var y = b.unsafe_offset(i)[]
    var z = x * y + x
    result.unsafe_offset(i)[] = z if z > 0 else Float32(0)


def main() raises:
    comptime length = 1024
    var a = List(length=length, fill=Float32(0))
    var b = List(length=length, fill=Float32(0))
    for i in range(length):
        a[i] = Float32(i - 512)
        b[i] = Float32(i % 5 - 2)

    var result = run[type_of(fused), fused](a, "fused", b)
    for i in range(length):
        var z = a[i] * b[i] + a[i]
        assert_equal(result[i], z if z > 0 else Float32(0))
    print("fused passed for", length, "elements")
