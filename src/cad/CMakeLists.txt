# Use the toolkit libraries directly. Some distribution configs import unrelated
# visualization targets and require a complete OCCT installation.
find_path(FACET_OCCT_INCLUDE Standard_Version.hxx PATH_SUFFIXES opencascade inc)
if(NOT FACET_OCCT_INCLUDE)
  message(FATAL_ERROR "FACET_OCCT needs OCCT 7.8/7.9 development files. Set CMAKE_PREFIX_PATH or disable FACET_OCCT.")
endif()
add_library(facet_cad STATIC import.cpp)
target_include_directories(facet_cad SYSTEM PRIVATE "${FACET_OCCT_INCLUDE}")
foreach(tk IN ITEMS TKDESTEP TKDEIGES TKXCAF TKCAF TKLCAF TKCDF TKXSBase TKMesh TKTopAlgo TKBRep TKMath TKernel)
  find_library(FACET_${tk} NAMES ${tk} REQUIRED)
  target_link_libraries(facet_cad PRIVATE "${FACET_${tk}}")
endforeach()
if(TARGET Facet)
  target_link_libraries(Facet PRIVATE facet_cad)
  target_compile_definitions(Facet PRIVATE FACET_OCCT=1)
endif()
add_executable(check_cad test.cpp)
target_link_libraries(check_cad PRIVATE facet_cad)
# External fixtures omitted: cad
add_executable(check_inspect test_inspect.cpp)
target_link_libraries(check_inspect PRIVATE facet_cad)
# External fixtures omitted: inspect
