#pragma once

#include "platform/video/deko3d/gpu_host.hpp"

namespace akira::platform::deko3d {

struct Planes {
    dk::ImageDescriptor luma;
    dk::ImageDescriptor chroma;
};

}
