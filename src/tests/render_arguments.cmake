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

# --version stops after argument validation, before any window, device or output file.
# Require the right diagnosis too. A missing library must never pass for a refused value.
function(check_render_arguments expected)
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

check_render_arguments(accepted --list-programs --frames 0)
check_render_arguments(accepted --width 0 --height 0)

foreach(mode IN ITEMS --record --benchmark)
    foreach(option IN ITEMS --width --height --frames)
        check_render_arguments("${option} must be positive" ${mode} ${option} 0)
    endforeach()
    check_render_arguments(accepted ${mode} --width 1 --height 1 --frames 1)
endforeach()

# The ten extra frames belong only to the benchmark. Option order must make no difference.
check_render_arguments("--frames exceeds" --frames 4294967286 --benchmark)
check_render_arguments("--frames exceeds" --benchmark --frames 4294967295)
check_render_arguments(accepted --benchmark --frames 4294967285)
check_render_arguments(accepted --record --frames 4294967295)

# The populated flight is a benchmark only. Never change a recording or a verification run.
check_render_arguments(accepted --benchmark --benchmark-creatures)
check_render_arguments(accepted --benchmark-creatures --benchmark)
check_render_arguments("--benchmark-creatures requires --benchmark" --benchmark-creatures)
foreach(mode IN ITEMS --record --debug --window --verify-senses --verify-scene --verify-acoustics --list-programs --list-gpus)
    check_render_arguments("--benchmark-creatures requires --benchmark" --benchmark --benchmark-creatures ${mode})
endforeach()
check_render_arguments("--benchmark-creatures requires --benchmark" --benchmark --program example --benchmark-creatures)
