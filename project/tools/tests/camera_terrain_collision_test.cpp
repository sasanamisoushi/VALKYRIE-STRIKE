#include "Game/Player/CameraTerrainCollision.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    using namespace CameraTerrainCollision;
    const Triangle floor{ { {-20, 0, -20}, {20, 0, -20}, {0, 0, 20} }, {0, 1, 0} };
    float t = 0.0f;
    Require(IntersectSegment({0, 2, 0}, {0, -2, -5}, floor, t) && std::abs(t - 0.5f) < 0.0001f,
        "Low camera boom must hit the ground");
    Triangle reverse = floor;
    std::swap(reverse.p[0], reverse.p[1]);
    Require(IntersectSegment({0, 2, 0}, {0, -2, -5}, reverse, t), "Reversed winding must still block camera");
    Require(!IntersectSegment({0, 2, 0}, {0, 2, -5}, floor, t), "Normal airborne camera must not be shortened");
    Require(!IntersectSegment({50, 2, 0}, {50, -2, 0}, floor, t), "Outside the terrain must not collide");

    Vector3 camera{0, -1, 0};
    RaiseAboveSurface(camera, floor, 0.35f, 2.0f);
    Require(std::abs(camera.y - 0.35f) < 0.0001f, "Underground camera must recover above ground");
    camera = {0, 5, 0};
    RaiseAboveSurface(camera, floor, 0.35f, 6.0f);
    Require(camera.y == 5, "Airborne camera must remain unchanged");

    Triangle slope = floor;
    for (auto& vertex : slope.p) vertex.y = vertex.x * 0.5f;
    camera = {0, -1, 0};
    RaiseAboveSurface(camera, slope, 0.35f, 2.0f);
    Require(camera.y > 0.5f, "Slope clearance must protect the near plane, not just camera center");

    Triangle roof = floor;
    for (auto& vertex : roof.p) vertex.y = 10;
    camera = {0, 2, 0};
    RaiseAboveSurface(camera, roof, 0.35f, 3.0f);
    Require(camera.y == 2, "Overhead roof must not lift the camera through the ceiling");
    std::cout << "Camera terrain collision tests passed\n";
}
