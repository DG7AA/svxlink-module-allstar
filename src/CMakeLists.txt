# The name of the module without the Module prefix
set(MODNAME AllStar)

# Module source code
set(MODSRC UsrpLink.cpp AmiClient.cpp)

# Versionsheader erzeugen (version/MODULE_ALLSTAR.h)
set(VER_MODULE_ALLSTAR 1.6.0)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/version)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/version/MODULE_ALLSTAR.h
  "#define MODULE_ALLSTAR_VERSION \"${VER_MODULE_ALLSTAR}\"\n")
include_directories(${CMAKE_CURRENT_BINARY_DIR})

# Build the plugin
add_library(Module${MODNAME} MODULE Module${MODNAME}.cpp ${MODSRC})
set_target_properties(Module${MODNAME} PROPERTIES PREFIX "")
set_property(TARGET Module${MODNAME} PROPERTY NO_SONAME 1)
target_link_libraries(Module${MODNAME} ${LIBS})

# Install targets
install(TARGETS Module${MODNAME} DESTINATION ${SVX_MODULE_INSTALL_DIR})
install(FILES ${MODNAME}.tcl DESTINATION ${SVX_SHARE_INSTALL_DIR}/events.d)
install_if_not_exists(Module${MODNAME}.conf
  ${SVX_SYSCONF_INSTALL_DIR}/svxlink.d
  )
