set(dirstaq_SRCS
   k4dirstat.cpp
   main.cpp
   ktreemapview.cpp
   kcleanupcollection.cpp
   kfileinfo.cpp
   kdirtreeview.cpp
   ktreemaptile.cpp
   kstdcleanup.cpp
   kcleanup.cpp
   kdirtree.cpp
   kexcluderules.cpp
   kdirreadjob.cpp
   kdirinfo.cpp
   kdirtreecache.cpp
   kdirstatsettings.cpp
   kcolorbutton.cpp
   kconfigcompat.cpp
 )

add_executable(dirstaq ${dirstaq_SRCS})

target_link_libraries(dirstaq
    Qt6::Widgets
    Qt6::Core5Compat
    ZLIB::ZLIB)

install(TARGETS dirstaq RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

########### install files ###############

install( FILES dirstaq.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications )
