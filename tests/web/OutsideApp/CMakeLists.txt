cmake_minimum_required(VERSION 3.15)
project(OutsideApp LANGUAGES CXX)

add_subdirectory("${LOKA_DIR}" loka)
loka_add_web_app(OutsideWeb OutsideFactory src/WebMain.cpp)
loka_add_web_previews(OutsidePreview)
loka_finalize_web_apps()
