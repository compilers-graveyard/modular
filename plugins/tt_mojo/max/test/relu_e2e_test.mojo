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


def relu(
    src: Pointer[Float32, ImmAnyOrigin],
    result: Pointer[Float32, MutAnyOrigin],
    n: Int,
):
    var i = global_idx.x
    if i >= n:
        return
    var x = src.unsafe_offset(i)[]
    result.unsafe_offset(i)[] = x if x > 0 else Float32(0)


def main() raises:
    comptime length = 1024
    var a = List(length=length, fill=Float32(0))
    for i in range(length):
        a[i] = Float32(i - 512) / 16

    var result = run[type_of(relu), relu](a, "relu")
    for i in range(length):
        var expected = a[i]
        if expected < 0:
            expected = Float32(0)
        assert_equal(result[i], expected)
    print("relu passed for", length, "elements")
