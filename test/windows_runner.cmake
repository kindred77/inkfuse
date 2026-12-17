# Check results as well as the exit code: the interactive runner catches
# errors and continues to read commands.
set(commands "load test/tpch/testdata\n")
foreach(mode Interpreted Compiled Hybrid ROF)
    string(APPEND commands "run q6 mode ${mode}\n")
endforeach()
string(APPEND commands "run q1 mode Interpreted\nrun q3 mode Interpreted\nrun q5 mode Interpreted\n")
string(APPEND commands "threads 2\nrun q6 mode Interpreted\nrun q6 mode Hybrid\nexit\n")
set(expected 6)
if(LLVM_ROOT)
    set(ENV{PATH} "${LLVM_ROOT}/bin;$ENV{PATH}")
    string(REPLACE "exit\n" "run q6 mode LLVM\nthreads 1\nrun q6 mode LLVM\nrun q1 mode LLVM\nrun q3 mode LLVM\nrun q5 mode LLVM\nexit\n" commands "${commands}")
    set(expected 8)
endif()
file(WRITE "runner-input.txt" "${commands}")
execute_process(COMMAND "${RUNNER}"
    WORKING_DIRECTORY "${REPO}"
    INPUT_FILE "${CMAKE_CURRENT_BINARY_DIR}/runner-input.txt"
    OUTPUT_VARIABLE output ERROR_VARIABLE errors RESULT_VARIABLE status)
message("${output}${errors}")
string(REGEX MATCHALL "77949[.]9186[\r\n]" totals "${output}")
list(LENGTH totals count)
if(LLVM_ROOT)
    foreach(pattern "JAPAN,187967[.]7118" "3430,4726[.]6775" "A,F,37474,37569624[.]64")
        string(REGEX MATCHALL "${pattern}" matches "${output}")
        list(LENGTH matches n)
        if(NOT n EQUAL 2)
            message(FATAL_ERROR "Expected matching interpreted and LLVM results")
        endif()
    endforeach()
endif()
if(NOT status STREQUAL "0" OR output MATCHES "failed" OR errors MATCHES "failed" OR
   NOT count EQUAL expected OR NOT output MATCHES "JAPAN,187967[.]7118" OR
   NOT output MATCHES "Produced 4 rows" OR NOT output MATCHES "Produced 8 rows")
    message(FATAL_ERROR "InkFuse runner smoke test failed (process result ${status})")
endif()
