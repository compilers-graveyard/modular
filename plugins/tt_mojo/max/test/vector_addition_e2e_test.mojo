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


def vec_add(
    a: Pointer[Float32, ImmAnyOrigin],
    b: Pointer[Float32, ImmAnyOrigin],
    result: Pointer[Float32, MutAnyOrigin],
    n: Int,
):
    var tid = global_idx.x
    if tid >= n:
        return
    result.unsafe_offset(tid)[] = (
        a.unsafe_offset(tid)[] + b.unsafe_offset(tid)[]
    )


def main() raises:
    comptime length = 1024
    var a = List(length=length, fill=Float32(0))
    var b = List(length=length, fill=Float32(0))
    for i in range(length):
        a[i] = Float32(i)
        b[i] = Float32((i % 2) * -i * 2)

    var result = run[type_of(vec_add), vec_add](a, "vector_add", b)
    for i in range(length):
        assert_equal(result[i], a[i] + b[i])
    print("vector_add passed for", length, "elements")
