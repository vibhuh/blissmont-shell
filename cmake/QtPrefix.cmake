# cmake/QtPrefix.cmake — put the installed Qt on CMAKE_PREFIX_PATH when nothing else has.
#
# WHY. Qt is installed OUTSIDE the project (online installer / aqt / distro), so CMake can
# only find it if told where it is. Every build instruction in this repo therefore carried a
# hand-typed `-DCMAKE_PREFIX_PATH=$HOME/Qt/6.8.3/gcc_64`, which meant a fresh worktree did not
# configure until someone remembered the exact patch version in that path — and a worktree
# that configures only with a magic flag is a worktree nobody configures.
#
# The test for "has someone already said where Qt is?" is a QUIET find_package, not an
# inspection of CMAKE_PREFIX_PATH: the vcpkg toolchain prepends its own installed tree to that
# variable on every configure, so "CMAKE_PREFIX_PATH is non-empty" is true in this project
# before any human has set anything, and keying off it made this module a silent no-op.
# Asking the finder is also the only check that is right by construction — an explicit
# -DCMAKE_PREFIX_PATH, a -DQt6_DIR, an environment CMAKE_PREFIX_PATH, a distro Qt on the
# default prefixes and a CI runner's QT_ROOT_DIR export all answer it the same way.
#
# When Qt is NOT already findable, probe where Qt is conventionally installed and APPEND the
# newest prefix that satisfies the minimum — append, so a prefix the caller did set keeps
# priority even when it turns out not to hold Qt:
#   1. $ENV{QT_ROOT_DIR}   (jurplel/install-qt-action exports this; so does the Qt installer)
#   2. ~/Qt/<ver>/<arch>, /opt/Qt/<ver>/<arch>, /usr/local/Qt/<ver>/<arch>
# Finding nothing is silent: find_package(Qt6 REQUIRED) then reports the miss in its own
# words, which is a better error than one invented here.
#
# QT_PREFIX_ARCH defaults to the Linux desktop layout; override it for a cross build.

set(QT_PREFIX_ARCH "gcc_64" CACHE STRING "Qt install arch directory to probe for (e.g. gcc_64)")

function(blissmont_resolve_qt_prefix MINIMUM_VERSION)
  find_package(Qt6 ${MINIMUM_VERSION} QUIET COMPONENTS Core)
  if(Qt6_FOUND)
    return()
  endif()
  # A failed QUIET lookup leaves Qt6_DIR=NOTFOUND in the cache, which would poison the real
  # find_package below even after the prefix is added. Clear it.
  unset(Qt6_DIR CACHE)

  # Candidate prefixes, most specific first. The per-version directories are filtered on the
  # version in their NAME (the Qt installer's own convention) rather than on a version read out
  # of the prefix: Qt6ConfigVersion.cmake delegates its PACKAGE_VERSION to an Impl file, so
  # grepping the obvious file finds nothing and silently skips a perfectly good Qt. The real
  # check is left to find_package(Qt6 ${MINIMUM_VERSION} REQUIRED) in the caller, which is the
  # only version test that cannot be wrong.
  set(_roots "")
  if(DEFINED ENV{QT_ROOT_DIR} AND EXISTS "$ENV{QT_ROOT_DIR}/lib/cmake/Qt6/Qt6Config.cmake")
    list(APPEND _roots "$ENV{QT_ROOT_DIR}")
  endif()
  foreach(_base "$ENV{HOME}/Qt" "/opt/Qt" "/usr/local/Qt")
    file(GLOB _versions LIST_DIRECTORIES true "${_base}/6.*")
    # Newest first: 6.8.10 must beat 6.8.9, so sort by version, not lexically.
    list(SORT _versions COMPARE NATURAL ORDER DESCENDING)
    foreach(_v ${_versions})
      get_filename_component(_name "${_v}" NAME)
      if(_name MATCHES "^[0-9]+\\.[0-9]+" AND _name VERSION_GREATER_EQUAL MINIMUM_VERSION
         AND EXISTS "${_v}/${QT_PREFIX_ARCH}/lib/cmake/Qt6/Qt6Config.cmake")
        list(APPEND _roots "${_v}/${QT_PREFIX_ARCH}")
      endif()
    endforeach()
  endforeach()

  if(_roots)
    list(GET _roots 0 _best)
    message(STATUS "Qt probed at ${_best} (pass -DCMAKE_PREFIX_PATH=<prefix> to override)")
    list(APPEND CMAKE_PREFIX_PATH ${_roots})
    set(CMAKE_PREFIX_PATH "${CMAKE_PREFIX_PATH}" PARENT_SCOPE)
  endif()
endfunction()
