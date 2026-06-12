#pragma once
#include <cstdint>
#include <godot_cpp/variant/color.hpp>

// Material ID constants and colour lookup for voxel terrain.
// IDs are stored as one byte per voxel in Chunk::material_data and baked into
// mesh vertex colours.  0 is always air; 1-11 are terrain/resource types.
namespace MaterialID {
    constexpr uint8_t Air       =  0;
    constexpr uint8_t Soil      =  1;  // surface / grass
    constexpr uint8_t Stone     =  2;
    constexpr uint8_t DeepStone =  3;
    constexpr uint8_t Coal      =  4;
    constexpr uint8_t Iron      =  5;
    constexpr uint8_t Copper    =  6;
    constexpr uint8_t Tin       =  7;
    constexpr uint8_t Gold      =  8;
    constexpr uint8_t Silver    =  9;
    constexpr uint8_t Gemstone  = 10;
    constexpr uint8_t Clay      = 11;
    constexpr uint8_t COUNT     = 12;
}

inline godot::Color material_color(uint8_t id) {
    switch (id) {
        case MaterialID::Soil:      return godot::Color(0.55f, 0.38f, 0.18f, 1.f);
        case MaterialID::Stone:     return godot::Color(0.50f, 0.50f, 0.50f, 1.f);
        case MaterialID::DeepStone: return godot::Color(0.28f, 0.28f, 0.36f, 1.f);
        case MaterialID::Coal:      return godot::Color(0.12f, 0.11f, 0.10f, 1.f);
        case MaterialID::Iron:      return godot::Color(0.65f, 0.50f, 0.38f, 1.f);
        case MaterialID::Copper:    return godot::Color(0.82f, 0.44f, 0.18f, 1.f);
        case MaterialID::Tin:       return godot::Color(0.72f, 0.72f, 0.80f, 1.f);
        case MaterialID::Gold:      return godot::Color(1.00f, 0.85f, 0.00f, 1.f);
        case MaterialID::Silver:    return godot::Color(0.90f, 0.90f, 0.95f, 1.f);
        case MaterialID::Gemstone:  return godot::Color(0.18f, 0.82f, 0.44f, 1.f);
        case MaterialID::Clay:      return godot::Color(0.80f, 0.60f, 0.50f, 1.f);
        default:                    return godot::Color(0.50f, 0.50f, 0.50f, 1.f);
    }
}
