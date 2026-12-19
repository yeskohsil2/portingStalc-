#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>

namespace collision {
struct Point { float x,y,z; };
struct Face { std::uint32_t a,b,c,flags; };
struct Header {
    std::uint32_t version, vertices, faces;
    Point low, high;
};
static_assert(sizeof(Header)==36 && sizeof(Point)==12 && sizeof(Face)==16);
static_assert(__BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__);

inline bool valid(Point v) {
    return std::abs(v.x)<=100000.f && std::abs(v.y)<=100000.f && std::abs(v.z)<=100000.f;
}

struct Model {
    Header header{};
    std::vector<Point> vertices;
    std::vector<Face> faces;

    explicit Model(const char* path) {
        auto closeFile=[](FILE* file){std::fclose(file);};
        std::unique_ptr<FILE,decltype(closeFile)> f(std::fopen(path,"rb"),closeFile);
        if (!f || std::fread(&header,sizeof(header),1,f.get())!=1)
            throw std::runtime_error("Cannot read level.cform");
        const auto& h=header;
        if (h.version!=4) throw std::runtime_error("Expected CFORM v4");
        if (h.vertices<3 || !h.faces || h.vertices>2000000 || h.faces>2000000 ||
            !valid(h.low) || !valid(h.high) || h.high.x<h.low.x ||
            h.high.y<h.low.y || h.high.z<h.low.z)
            throw std::runtime_error("Invalid CFORM bounds or count");
        const size_t expected=sizeof(h)+h.vertices*sizeof(Point)+h.faces*sizeof(Face);
        if (std::fseek(f.get(),0,SEEK_END) || std::ftell(f.get())!=static_cast<long>(expected) ||
            std::fseek(f.get(),sizeof(h),SEEK_SET))
            throw std::runtime_error("Unexpected CFORM size");
        vertices.resize(h.vertices);
        faces.resize(h.faces);
        if (std::fread(vertices.data(),sizeof(Point),h.vertices,f.get())!=h.vertices ||
            std::fread(faces.data(),sizeof(Face),h.faces,f.get())!=h.faces)
            throw std::runtime_error("Incomplete CFORM");
        for(auto p:vertices) if(!valid(p)) throw std::runtime_error("Invalid CFORM vertex");
        for(auto t:faces) if(t.a>=h.vertices || t.b>=h.vertices || t.c>=h.vertices)
            throw std::runtime_error("Invalid CFORM index");
    }
};
}
