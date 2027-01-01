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

# A passing suite and a real report are both required. The sample prints only at derez.
execute_process(COMMAND "${HOST_TESTS}" RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE errors)
message("${output}${errors}")
if(NOT status STREQUAL "0")
    message(FATAL_ERROR "The world host suite failed with ${status}.")
endif()
string(FIND "${output}" "Watched 2 ticks from 417. At tick 423 the first eye read 0.625 and the first ear received 0.375." found)
if(found EQUAL -1)
    message(FATAL_ERROR "The watcher did not report the last pair for tick 423.")
endif()
