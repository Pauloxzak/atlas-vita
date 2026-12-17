project(AtlasVita)

set(VITA_APP_NAME "Atlas Vita")
set(VITA_TITLEID  "ATLSVITA1")

set(VITA_VERSION  "00.01")

set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d PARENTAL_LEVEL=1 -s CATEGORY=gdb")
set(VITA_MAKE_FSELF_FLAGS "${VITA_MAKE_FSELF_FLAGS} -a 0x2808000000000000")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -Wno-format-truncation")

add_executable(${PROJECT_NAME}
  src/main.c
  src/np.h src/rtc.h
  src/dateedit.c src/dateedit.h
  src/listbox.c src/listbox.h
  src/textbox.c src/textbox.h
  src/trophy.c src/trophy.h
)

add_dependencies(${PROJECT_NAME} user_stubs)

target_include_directories(${PROJECT_NAME}
  PRIVATE ../user/src ../kernel/src
)

target_link_libraries(${PROJECT_NAME}
  -L${CMAKE_BINARY_DIR}/user/user_stubs
  SceAppMgrUser_stub_weak
  vita2d
  ScePvf_stub_weak
  SceAppMgr_stub
  SceAppUtil_stub
  SceCtrl_stub
  SceDisplay_stub
  SceGxm_stub
  SceNpTrophy_stub
  SceSysmodule_stub
  ScePgf_stub_weak
  SceCommonDialog_stub
  taihen_stub
  freetype
  png16
  bz2
  z
  m
)

vita_create_self(eboot.bin ${PROJECT_NAME} UNSAFE)

vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}

  FILE ${CMAKE_BINARY_DIR}/kernel/kernel.skprx module/kernel.skprx
  FILE ${CMAKE_BINARY_DIR}/user/user.suprx module/user.suprx

  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/livearea/contents/bg0.png sce_sys/livearea/contents/bg0.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  FILE assets/fonts/NotoSans-Variable.ttf assets/fonts/NotoSans-Variable.ttf
  FILE assets/fonts/OFL.txt assets/fonts/OFL.txt
)
