set(sources
    Constants.h Constants.cpp
    NonCopyable.h
    AlignedArray.h
    FastQueue.h
    SafeDeletingQObjectPtr.h
    ScopedIncDec.h
    Span.h VirtualFunction.h FlagOps.h
    AutoRemovingFile.cpp AutoRemovingFile.h
    Proximity.cpp Proximity.h
    Property.h
    PropertyFactory.cpp PropertyFactory.h
    PropertySet.cpp PropertySet.h
    GridLineTraverser.cpp GridLineTraverser.h
    LineIntersectionScalar.cpp LineIntersectionScalar.h
    XmlMarshaller.cpp XmlMarshaller.h
    XmlUnmarshaller.cpp XmlUnmarshaller.h
    StaticPool.h
    DynamicPool.h
    NumericTraits.h
    TaskStatus.h
    VecNT.h
    VecT.h
    MatMNT.h
    MatT.h
    PriorityQueue.h
    Grid.h
    ValueConv.h
    Hashes.h
    BlockCache.cpp BlockCache.h
    CpuInfo.cpp CpuInfo.h
    SystemInfoParsing.cpp SystemInfoParsing.h
    SystemMemory.cpp SystemMemory.h
    Utils.cpp Utils.h)

add_library(foundation STATIC ${sources})
target_link_libraries(foundation PUBLIC ${Qt_Core_lib} ${Qt_Xml_lib} ${Qt_Gui_lib})
target_include_directories(foundation PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if (WIN32)
  target_link_libraries(foundation PUBLIC psapi)
endif()

if (BUILD_TESTS)
  add_subdirectory(tests)
endif()
