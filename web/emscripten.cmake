# Emscripten (WebAssembly) build settings for Mighty Mike / Power Pete.
# Included from the top-level CMakeLists.txt when configured with emcmake.
#
# Output (in the build directory): MightyMike.js (ES module factory), MightyMike.wasm, MightyMike.data.
# The page imports MightyMike.js and calls createMightyMike({ canvas, ... }); see web/pre.js.

set_target_properties(${GAME_TARGET} PROPERTIES SUFFIX ".js")

target_compile_options(${GAME_TARGET} PRIVATE -Wno-unused-parameter -Wno-shadow -Wno-sign-compare)

set(WEB_ASYNC_MODE "ASYNCIFY" CACHE STRING "How blocking loops yield to the browser: ASYNCIFY or JSPI")

if(WEB_ASYNC_MODE STREQUAL "JSPI")
	# JSPI wraps JS-exception "invoke_" imports as suspending, which breaks C++ static constructors;
	# use native wasm exceptions instead (also smaller and faster). Swap the flag on both targets.
	foreach(_t ${GAME_TARGET} Pomme)
		get_target_property(_opts ${_t} COMPILE_OPTIONS)
		list(TRANSFORM _opts REPLACE "^-fexceptions$" "-fwasm-exceptions")
		set_property(TARGET ${_t} PROPERTY COMPILE_OPTIONS ${_opts})
	endforeach()
	set(_web_async_flags -sJSPI=1 -fwasm-exceptions)
else()
	set(_web_async_flags -sASYNCIFY=1 -sASYNCIFY_STACK_SIZE=262144 -fexceptions)
endif()

target_link_options(${GAME_TARGET} PRIVATE
	${_web_async_flags}				# loops block (SDL_Delay/present yield to the browser); Pomme quits by throwing Pomme::QuitRequest
	-sSTACK_SIZE=4MB
	-sINITIAL_MEMORY=64MB
	-sALLOW_MEMORY_GROWTH=1
	-sMODULARIZE=1
	-sEXPORT_ES6=1
	-sEXPORT_NAME=createMightyMike
	-sENVIRONMENT=web
	-sDYNAMIC_EXECUTION=0			# no eval/new Function: the host page's CSP forbids them
	-sEXIT_RUNTIME=0
	-sFORCE_FILESYSTEM=1
	-sGL_ENABLE_GET_PROC_ADDRESS=1	# SDL's GLES2 renderer looks GL entry points up by name
	-sEXPORTED_RUNTIME_METHODS=FS,ENV,HEAPU8
	-lidbfs.js
	--pre-js ${CMAKE_SOURCE_DIR}/web/pre.js
	"SHELL:--preload-file ${GAME_DATADIR}@/Data"
	"SHELL:--exclude-file *.xcf"
	"SHELL:--exclude-file *legalorig.tga"
)

# Relink when the pre-js changes
set_property(TARGET ${GAME_TARGET} APPEND PROPERTY LINK_DEPENDS ${CMAKE_SOURCE_DIR}/web/pre.js)
