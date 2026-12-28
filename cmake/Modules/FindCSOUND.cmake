# Try to find the Csound library.
# Once done this will define:
#  CSOUND_FOUND - System has the Csound library
#  CSOUND_INCLUDE_DIRS - The Csound include directories.
#  CSOUND_LIBRARIES - The libraries needed to use the Csound library.

find_package(PkgConfig QUIET)

set(_csound_hints)
if(CSOUND_ROOT)
  list(APPEND _csound_hints "${CSOUND_ROOT}/include" "${CSOUND_ROOT}/Headers")
endif()
if(CSOUND_INCLUDE_DIR_HINT)
  list(APPEND _csound_hints "${CSOUND_INCLUDE_DIR_HINT}")
endif()

if(PKG_CONFIG_FOUND)
  pkg_check_modules(PC_CSOUND QUIET csound64 csound)
  if(PC_CSOUND_FOUND)
    list(APPEND _csound_hints ${PC_CSOUND_INCLUDE_DIRS})
  endif()
endif()

if(APPLE)
  set(_csound_framework_hints
    "$ENV{HOME}/Library/Frameworks/CsoundLib64.framework"
    /Library/Frameworks/CsoundLib64.framework
    "$ENV{HOME}/Library/Frameworks/CsoundLib.framework"
    /Library/Frameworks/CsoundLib.framework
    ${CSOUND_FRAMEWORK_DIR_HINT})

  find_path(CSOUND_FRAMEWORK "Headers/csound.h" HINTS ${_csound_framework_hints})
  if(CSOUND_FRAMEWORK)
    set(_csound_hints "${CSOUND_FRAMEWORK}/Headers" ${_csound_hints})
  endif()
endif()

if(APPLE)
  find_path(CSOUND_INCLUDE_DIR csound.h HINTS ${_csound_hints})
  find_library(CSOUND_LIBRARY
    NAMES CsoundLib64 CsoundLib
    HINTS
      "$ENV{HOME}/Library/Frameworks/CsoundLib64.framework"
      /Library/Frameworks/CsoundLib64.framework
      "$ENV{HOME}/Library/Frameworks/CsoundLib.framework"
      /Library/Frameworks/CsoundLib.framework
      ${CSOUND_LIBRARY_DIR_HINT})
else()
  find_path(CSOUND_INCLUDE_DIR csound.h
    PATH_SUFFIXES csound
    HINTS ${_csound_hints} ${PC_CSOUND_INCLUDE_DIRS})
  find_library(CSOUND_LIBRARY
    NAMES csound64 csound
    HINTS ${CSOUND_LIBRARY_DIR_HINT} ${PC_CSOUND_LIBRARY_DIRS})
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(CSOUND
  REQUIRED_VARS CSOUND_LIBRARY CSOUND_INCLUDE_DIR)
mark_as_advanced(CSOUND_INCLUDE_DIR CSOUND_LIBRARY CSOUND_FRAMEWORK)

set(CSOUND_INCLUDE_DIRS ${CSOUND_INCLUDE_DIR})
set(CSOUND_LIBRARIES ${CSOUND_LIBRARY})

if(NOT TARGET Csound::Csound AND CSOUND_FOUND)
  if(APPLE AND CSOUND_FRAMEWORK)
    add_library(Csound::Csound SHARED IMPORTED)
    set_target_properties(Csound::Csound PROPERTIES
      IMPORTED_LOCATION "${CSOUND_LIBRARY}"
      INTERFACE_INCLUDE_DIRECTORIES "${CSOUND_FRAMEWORK}/Headers")
  else()
    add_library(Csound::Csound UNKNOWN IMPORTED)
    set_target_properties(Csound::Csound PROPERTIES
      IMPORTED_LOCATION "${CSOUND_LIBRARY}"
      INTERFACE_INCLUDE_DIRECTORIES "${CSOUND_INCLUDE_DIR}")
  endif()
endif()
