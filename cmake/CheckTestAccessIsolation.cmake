# Keeps test access out of production code. Run by CTest as: cmake -DSOURCE_DIR=<repo>/src -P this file.
#
# Check programs reach private members only through a nested <Class>::TestAccess class that is
# defined in <Class>TestAccess.h. Three rules:
#   1. No header names a test class as a friend (friend class ...Checks, ...Test, ...Tests, ...Probe).
#   2. Only check programs include a *TestAccess.h header: a file named *Checks.cpp, or any file
#      under app/checks/. A production file that includes one would link test code into the product.
#   3. Each X::TestAccess is defined once (a second definition in another header would be an ODR
#      violation between check programs).

cmake_minimum_required(VERSION 3.20)

if(NOT SOURCE_DIR)
  message(FATAL_ERROR "Pass -DSOURCE_DIR=<path to the src folder>")
endif()

set(problems "")

file(GLOB_RECURSE headers "${SOURCE_DIR}/*.h" "${SOURCE_DIR}/*.hpp")
file(GLOB_RECURSE sources "${SOURCE_DIR}/*.cpp" "${SOURCE_DIR}/*.h" "${SOURCE_DIR}/*.hpp")

# Rule 1.
foreach(header IN LISTS headers)
  file(STRINGS "${header}" friend_lines REGEX "^[ \t]*friend[ \t]+(class|struct)[ \t]+[A-Za-z0-9_:]*(Checks|Test|Tests|Probe)[ \t]*;")
  foreach(line IN LISTS friend_lines)
    file(RELATIVE_PATH shown "${SOURCE_DIR}" "${header}")
    string(STRIP "${line}" line)
    list(APPEND problems "${shown}: names a test class as friend: ${line}")
  endforeach()
endforeach()

# Rules 2 and 3.
set(definitions "")
foreach(source IN LISTS sources)
  file(RELATIVE_PATH shown "${SOURCE_DIR}" "${source}")
  get_filename_component(file_name "${source}" NAME)
  if(file_name MATCHES "TestAccess\\.h$")
    file(STRINGS "${source}" definition_lines REGEX "^[ \t]*class[ \t]+[A-Za-z0-9_:]+::TestAccess[ \t]*(\\{|$)")
    foreach(line IN LISTS definition_lines)
      string(REGEX REPLACE "^[ \t]*class[ \t]+([A-Za-z0-9_:]+::TestAccess).*$" "\\1" defined "${line}")
      if(defined IN_LIST definitions)
        list(APPEND problems "${shown}: ${defined} is defined a second time")
      endif()
      list(APPEND definitions "${defined}")
    endforeach()
    continue()
  endif()
  set(is_check_file FALSE)
  if(file_name MATCHES "Checks\\.cpp$" OR shown MATCHES "^app/checks/")
    set(is_check_file TRUE)
  endif()
  if(NOT is_check_file)
    file(STRINGS "${source}" include_lines REGEX "^[ \t]*#[ \t]*include[ \t]+[\"<][^\">]*TestAccess\\.h[\">]")
    foreach(line IN LISTS include_lines)
      string(STRIP "${line}" line)
      list(APPEND problems "${shown}: production code includes a test access header: ${line}")
    endforeach()
  endif()
endforeach()

if(problems)
  list(JOIN problems "\n  " text)
  message(FATAL_ERROR "test access isolation: violations\n  ${text}")
endif()

list(LENGTH definitions definition_count)
message(STATUS "test access isolation: clean (${definition_count} TestAccess classes)")
