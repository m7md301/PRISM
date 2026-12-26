// stb_image_write's implementation for PRISM's app: the Nemotron decoder writes
// its PNG with stbi_write_png. sdcpp's copy lives in examples/common/media_io.cpp,
// which this link does not pull in.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
