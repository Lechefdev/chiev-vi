# Chiev-VI-Setup.exe: the installer for people who have never installed a mod. The core, the menu, the native table
# and the languages are built into it as resources; see setup.cpp.
set(CHIEV_VERSION "0.6.0" CACHE STRING "Chiev VI version shown by the installer")
find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(setup_bin ${CMAKE_CURRENT_BINARY_DIR})
set(lang_src ${PROJECT_SOURCE_DIR}/samples/trainer/lang)
set(lang_out ${setup_bin}/lang/ar.txt ${setup_bin}/lang/es.txt ${setup_bin}/lang/fr.txt ${setup_bin}/lang/pt.txt ${setup_bin}/lang/zh.txt)
add_custom_command(OUTPUT ${lang_out}
                   COMMAND ${Python3_EXECUTABLE} ${lang_src}/make_lang.py ${setup_bin}/lang
                   DEPENDS ${lang_src}/translations.txt ${lang_src}/make_lang.py
                   COMMENT "Chiev VI setup: language files")

# Windows wants four numbers: 0.5 -> 0,5,0,0 and 0.5.1 -> 0,5,1,0.
string(REPLACE "." ";" chiev_version_parts "${CHIEV_VERSION}")
list(LENGTH chiev_version_parts chiev_version_count)
while(chiev_version_count LESS 4)
  list(APPEND chiev_version_parts 0)
  math(EXPR chiev_version_count "${chiev_version_count} + 1")
endwhile()
string(REPLACE ";" "," CHIEV_VERSION_RC "${chiev_version_parts}")
configure_file(payload_ids.h.in ${setup_bin}/payload_ids.h @ONLY)
set(natives ${PROJECT_SOURCE_DIR}/nativedb/db/1794606036/native_table_full.json)
# One file per configuration (Visual Studio builds Debug and Release from one tree); rc.exe is file-tracked by
# MSBuild, so a change in a packed file rebuilds the resources.
file(GENERATE OUTPUT ${setup_bin}/payload_$<CONFIG>.rc CONTENT
"#include \"payload_ids.h\"
#include <winres.h>
IDR_SHVI_CORE RCDATA \"$<TARGET_FILE:shvi_core>\"
IDR_TRAINER RCDATA \"$<TARGET_FILE:trainer>\"
IDR_NATIVES RCDATA \"${natives}\"
IDR_LANG_AR RCDATA \"${setup_bin}/lang/ar.txt\"
IDR_LANG_ES RCDATA \"${setup_bin}/lang/es.txt\"
IDR_LANG_FR RCDATA \"${setup_bin}/lang/fr.txt\"
IDR_LANG_PT RCDATA \"${setup_bin}/lang/pt.txt\"
IDR_LANG_ZH RCDATA \"${setup_bin}/lang/zh.txt\"
VS_VERSION_INFO VERSIONINFO
FILEVERSION CHIEV_VERSION_RC
PRODUCTVERSION CHIEV_VERSION_RC
FILEOS VOS_NT_WINDOWS32
FILETYPE VFT_APP
BEGIN
  BLOCK \"StringFileInfo\"
  BEGIN
    BLOCK \"040904b0\"
    BEGIN
      VALUE \"CompanyName\", \"Chiev VI (open source, github.com/Lechefdev/chiev-vi)\"
      VALUE \"FileDescription\", \"Chiev VI installer\"
      VALUE \"FileVersion\", \"${CHIEV_VERSION}\"
      VALUE \"ProductName\", \"Chiev VI\"
      VALUE \"ProductVersion\", \"${CHIEV_VERSION}\"
      VALUE \"LegalCopyright\", \"GPL-3.0-or-later\"
      VALUE \"OriginalFilename\", \"Chiev-VI-Setup.exe\"
    END
  END
  BLOCK \"VarFileInfo\"
  BEGIN
    VALUE \"Translation\", 0x409, 1200
  END
END
")

add_executable(chiev_vi_setup WIN32 setup.cpp ${setup_bin}/payload_$<CONFIG>.rc setup.manifest ${lang_out})
set_target_properties(chiev_vi_setup PROPERTIES OUTPUT_NAME Chiev-VI-Setup)
target_include_directories(chiev_vi_setup PRIVATE ${setup_bin})
target_compile_definitions(chiev_vi_setup PRIVATE UNICODE _UNICODE)
target_link_libraries(chiev_vi_setup PRIVATE comctl32 shell32 ole32 advapi32 winhttp bcrypt)
add_dependencies(chiev_vi_setup shvi_core trainer)
