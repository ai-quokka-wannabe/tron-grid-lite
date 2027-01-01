# Copyright (C) 2026 The AiQuokkaWannabe Authors <https://github.com/ai-quokka-wannabe/tron-grid-lite>
#
# This program is free software: you can redistribute it and/or modify it under the terms of
# the GNU General Public License as published by the Free Software Foundation, either version
# 3 of the License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
# without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
# See the GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along with this program.
# If not, see <https://www.gnu.org/licenses/>.

# --version allows us to check a valid invocation without a device or a live world.
function(check_watch expected)
    execute_process(COMMAND "${GRID}" --version ${ARGN}
        RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors TIMEOUT 10)
    if(expected STREQUAL "accepted")
        if(NOT status STREQUAL "0" OR NOT output MATCHES "Link protocol")
            message(SEND_ERROR "${ARGN} should be accepted. Got ${status} ${output} ${errors}")
        endif()
    elseif(NOT status STREQUAL "1" OR NOT "${output}${errors}" MATCHES "Fatal error: ${expected}")
        message(SEND_ERROR "${ARGN} should report ${expected}. Got ${status} ${output} ${errors}")
    endif()
endfunction()

check_watch(accepted 127.0.0.1:47000 --watch tgl_watcher --ticks 5)
check_watch(accepted --watch tgl_watcher)
check_watch(accepted --gpu 0 --verbose --watch tgl_watcher --ticks 2)
check_watch("--watch needs a value" --watch)
check_watch("--watch needs a valid Program name" --watch --ticks 5)
check_watch("Choose one Program" --watch tgl_watcher --watch tgl_watcher)
check_watch("Choose one Program" --watch tgl_watcher --program tgl_watcher)
check_watch("Choose one Program" --program tgl_watcher --watch tgl_watcher)
foreach(mode IN ITEMS --window --debug --benchmark --record --verify-scene --verify-acoustics --verify-senses --list-programs --list-gpus --mute)
    check_watch("Run --watch.*--ticks" --watch tgl_watcher ${mode})
endforeach()
check_watch("Run --watch.*--ticks" --watch tgl_watcher --replay test.disk)
foreach(option IN ITEMS --frames --height --width --output)
    check_watch("Run --watch.*--ticks" --watch tgl_watcher ${option} 1)
    check_watch("Run --watch.*--ticks" ${option} 1 --watch tgl_watcher)
endforeach()
