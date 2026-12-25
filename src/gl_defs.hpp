#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <GL/gl.h>
#include <cstdint>
#include <cstddef>

using GLchar = char;
using GLsizeiptr = std::ptrdiff_t;
using GLuint64 = std::uint64_t;

// Framebuffer constants
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER                    0x8D40
#define GL_READ_FRAMEBUFFER               0x8CA8
#define GL_DRAW_FRAMEBUFFER               0x8CA9
#define GL_FRAMEBUFFER_BINDING            0x8CA6
#define GL_DRAW_FRAMEBUFFER_BINDING       0x8CA6
#define GL_READ_FRAMEBUFFER_BINDING       0x8CAA
#define GL_RENDERBUFFER                   0x8D41
#define GL_COLOR_ATTACHMENT0              0x8CE0
#define GL_COLOR_ATTACHMENT1              0x8CE1
#define GL_CURRENT_PROGRAM                0x8B8D
#define GL_DEPTH_STENCIL_ATTACHMENT       0x821A
#define GL_DEPTH24_STENCIL8               0x88F0
#define GL_FRAMEBUFFER_COMPLETE           0x8CD5
#endif

// Texture / format constants
#ifndef GL_RGBA16F
#define GL_RGBA16F                        0x881A
#define GL_RGB16F                         0x881B
#define GL_R11F_G11F_B10F                 0x8C3A
#define GL_HALF_FLOAT                     0x140B
#define GL_CLAMP_TO_EDGE                  0x812F
#define GL_SRGB8_ALPHA8                   0x8C43
#define GL_TEXTURE0                       0x84C0
#define GL_ACTIVE_TEXTURE                 0x84E0
#define GL_TEXTURE_BINDING_2D             0x8069
#endif

// PBO / Buffer constants
#ifndef GL_PIXEL_PACK_BUFFER
#define GL_PIXEL_PACK_BUFFER              0x88EB
#define GL_PIXEL_PACK_BUFFER_BINDING      0x88ED
#define GL_STREAM_READ                    0x88E1
#define GL_READ_ONLY                      0x88B8
#endif

// Blend constants
#ifndef GL_BLEND_SRC_RGB
#define GL_BLEND_SRC_RGB                  0x80C9
#define GL_BLEND_DST_RGB                  0x80C8
#define GL_BLEND_SRC_ALPHA                0x80CB
#define GL_BLEND_DST_ALPHA                0x80CA
#endif

// GL_EXT_memory_object / GL_EXT_memory_object_win32 / LUID constants
#ifndef GL_DEVICE_LUID_EXT
#define GL_DEVICE_LUID_EXT                0x9599
#define GL_LUID_SIZE_EXT                  8
#define GL_HANDLE_TYPE_D3D11_IMAGE_EXT    0x958B
#define GL_HANDLE_TYPE_D3D11_IMAGE_KMT_EXT 0x958C
#define GL_DEDICATED_MEMORY_OBJECT_EXT    0x9581
#define GL_TILING_TYPES_EXT               0x9583
#define GL_OPTIMAL_TILING_EXT             0x9584
#define GL_TEXTURE_TILING_EXT             0x9580
#endif

// WGL_NV_DX_interop2 constants
#ifndef WGL_ACCESS_READ_ONLY_NV
#define WGL_ACCESS_READ_ONLY_NV           0x00000000
#define WGL_ACCESS_READ_WRITE_NV          0x00000001
#define WGL_ACCESS_WRITE_DISCARD_NV       0x00000002
#endif

// GL function pointer typedefs
using PFNGLGENFRAMEBUFFERSPROC = void(APIENTRY*)(GLsizei n, GLuint* framebuffers);
using PFNGLDELETEFRAMEBUFFERSPROC = void(APIENTRY*)(GLsizei n, const GLuint* framebuffers);
using PFNGLBINDFRAMEBUFFERPROC = void(APIENTRY*)(GLenum target, GLuint framebuffer);
using PFNGLFRAMEBUFFERTEXTURE2DPROC = void(APIENTRY*)(GLenum target, GLenum attachment, GLenum textarget, GLuint texture, GLint level);
using PFNGLFRAMEBUFFERRENDERBUFFERPROC = void(APIENTRY*)(GLenum target, GLenum attachment, GLenum renderbuffertarget, GLuint renderbuffer);
using PFNGLCHECKFRAMEBUFFERSTATUSPROC = GLenum(APIENTRY*)(GLenum target);
using PFNGLDRAWBUFFERSPROC = void(APIENTRY*)(GLsizei n, const GLenum* bufs);
using PFNGLBLITFRAMEBUFFERPROC = void(APIENTRY*)(GLint srcX0, GLint srcY0, GLint srcX1, GLint srcY1, GLint dstX0, GLint dstY0, GLint dstX1, GLint dstY1, GLbitfield mask, GLenum filter);

using PFNGLGENRENDERBUFFERSPROC = void(APIENTRY*)(GLsizei n, GLuint* renderbuffers);
using PFNGLDELETERENDERBUFFERSPROC = void(APIENTRY*)(GLsizei n, const GLuint* renderbuffers);
using PFNGLBINDRENDERBUFFERPROC = void(APIENTRY*)(GLenum target, GLuint renderbuffer);
using PFNGLRENDERBUFFERSTORAGEPROC = void(APIENTRY*)(GLenum target, GLenum internalformat, GLsizei width, GLsizei height);

using PFNGLBLENDFUNCSEPARATEPROC = void(APIENTRY*)(GLenum sfactorRGB, GLenum dfactorRGB, GLenum sfactorAlpha, GLenum dfactorAlpha);
using PFNGLGETUNIFORMLOCATIONPROC = GLint(APIENTRY*)(GLuint program, const GLchar* name);
using PFNGLGETUNIFORMIVPROC = void(APIENTRY*)(GLuint program, GLint location, GLint* params);
using PFNGLUNIFORM1FPROC = void(APIENTRY*)(GLint location, GLfloat v0);

// PBO
using PFNGLGENBUFFERSPROC = void(APIENTRY*)(GLsizei n, GLuint* buffers);
using PFNGLDELETEBUFFERSPROC = void(APIENTRY*)(GLsizei n, const GLuint* buffers);
using PFNGLBINDBUFFERPROC = void(APIENTRY*)(GLenum target, GLuint buffer);
using PFNGLBUFFERDATAPROC = void(APIENTRY*)(GLenum target, GLsizeiptr size, const void* data, GLenum usage);
using PFNGLMAPBUFFERPROC = void*(APIENTRY*)(GLenum target, GLenum access);
using PFNGLUNMAPBUFFERPROC = GLboolean(APIENTRY*)(GLenum target);

// WGL_NV_DX_interop2
using PFNWGLDXOPENDEVICENVPROC = HANDLE(WINAPI*)(void* dxDevice);
using PFNWGLDXCLOSEDEVICENVPROC = BOOL(WINAPI*)(HANDLE hDevice);
using PFNWGLDXREGISTEROBJECTNVPROC = HANDLE(WINAPI*)(HANDLE hDevice, void* dxObject, GLuint name, GLenum type, GLenum access);
using PFNWGLDXUNREGISTEROBJECTNVPROC = BOOL(WINAPI*)(HANDLE hDevice, HANDLE hObject);
using PFNWGLDXLOCKOBJECTSNVPROC = BOOL(WINAPI*)(HANDLE hDevice, GLint count, HANDLE* hObjects);
using PFNWGLDXUNLOCKOBJECTSNVPROC = BOOL(WINAPI*)(HANDLE hDevice, GLint count, HANDLE* hObjects);

// GL_EXT_memory_object / win32
using PFNGLGETUNSIGNEDBYTEVEXTPROC = void(APIENTRY*)(GLenum pname, GLubyte* data);
using PFNGLCREATEMEMORYOBJECTSEXTPROC = void(APIENTRY*)(GLsizei n, GLuint* memoryObjects);
using PFNGLDELETEMEMORYOBJECTSEXTPROC = void(APIENTRY*)(GLsizei n, const GLuint* memoryObjects);
using PFNGLIMPORTMEMORYWIN32HANDLEEXTPROC = void(APIENTRY*)(GLuint memory, GLuint64 size, GLenum handleType, void* handle);
using PFNGLTEXSTORAGEMEM2DEXTPROC = void(APIENTRY*)(GLenum target, GLsizei levels, GLenum internalFormat, GLsizei width, GLsizei height, GLuint memory, GLuint64 offset);
using PFNGLMEMORYOBJECTPARAMETERIVEXTPROC = void(APIENTRY*)(GLuint memoryObject, GLenum pname, const GLint* params);
