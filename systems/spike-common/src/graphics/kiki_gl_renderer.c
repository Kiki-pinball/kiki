#include "graphics/kiki_gl_renderer.h"
#include "host/diagnostic_env.h"

#include "graphics/guest/gl_proto.h"
#include "graphics/kiki_display_d3d11.h"
#include "graphics/kiki_rgb24.h"
#include "host/run_log.h"
#include "host/host_thread.h"
#include "host/sha256.h"
#include "host/utf8_path.h"
#include "video/kiki_video_decoder.h"
#if defined(_WIN32)
#include "video/kiki_video_d3d11.h"
#include "video/kiki_video_mf.h"
#endif

#include <errno.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__SSE2__) || defined(_M_X64) || \
	(defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#define KIKI_GL_SCALE_SSE2 1
#include <emmintrin.h>
#elif defined(__aarch64__) || defined(__ARM_NEON)
#define KIKI_GL_SCALE_NEON 1
#include <arm_neon.h>
#endif

#define GL_DAEMON_LOG(scope, ...) \
	kiki_run_log_host_printf("gl_daemon.log", (scope), __VA_ARGS__)

#if defined(_MSC_VER)
#define KIKI_GL_THREAD_LOCAL __declspec(thread)
#else
#define KIKI_GL_THREAD_LOCAL _Thread_local
#endif
#include <wchar.h>

#if defined(_WIN32)
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#else
#include <dlfcn.h>
#include <fcntl.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#endif

typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLbitfield;
typedef unsigned char GLboolean;
typedef unsigned char GLubyte;
typedef char GLchar;
typedef float GLfloat;
typedef ptrdiff_t GLsizeiptr;
typedef ptrdiff_t GLintptr;
typedef uint64_t GLuint64;
typedef void *GLsync;

typedef void *EGLDisplay;
typedef void *EGLConfig;
typedef void *EGLContext;
typedef void *EGLSurface;
typedef void *EGLDeviceEXT;
typedef void *EGLImageKHR;
typedef intptr_t EGLAttrib;
typedef int EGLBoolean;
typedef int EGLint;
typedef unsigned int EGLenum;
typedef intptr_t EGLsizeiANDROID;
typedef void (*EGLProc)(void);
typedef void (*EGLSetBlobFuncANDROID)(
	const void *key, EGLsizeiANDROID key_size,
	const void *value, EGLsizeiANDROID value_size);
typedef EGLsizeiANDROID (*EGLGetBlobFuncANDROID)(
	const void *key, EGLsizeiANDROID key_size,
	void *value, EGLsizeiANDROID value_size);

#define EGL_FALSE 0
#define EGL_TRUE 1
#define EGL_DEFAULT_DISPLAY ((void *)0)
#define EGL_NO_DISPLAY ((EGLDisplay)0)
#define EGL_NO_CONTEXT ((EGLContext)0)
#define EGL_NO_SURFACE ((EGLSurface)0)
#define EGL_NO_IMAGE_KHR ((EGLImageKHR)0)
#define EGL_NONE 0x3038
#define EGL_EXTENSIONS 0x3055
#define EGL_DRAW 0x3059
#define EGL_READ 0x305a
#define EGL_DEVICE_EXT 0x322c
#define EGL_DRM_RENDER_NODE_FILE_EXT 0x3377
#define EGL_D3D11_DEVICE_ANGLE 0x33a1
#define EGL_D3D11_TEXTURE_ANGLE 0x3484
#if defined(__APPLE__)
#include <CoreFoundation/CoreFoundation.h>
#define KIKI_GL_IOSURFACE_CACHE_CAPACITY 8u
#endif


/* EGL_ANGLE_iosurface_client_buffer */
#define EGL_IOSURFACE_ANGLE 0x3454
#define EGL_IOSURFACE_PLANE_ANGLE 0x345a
#define EGL_TEXTURE_RECTANGLE_ANGLE 0x345b
#define GL_TEXTURE_RECTANGLE_ANGLE 0x84f5
#define EGL_TEXTURE_TYPE_ANGLE 0x345c
#define EGL_TEXTURE_INTERNAL_FORMAT_ANGLE 0x345d
#define EGL_TEXTURE_FORMAT 0x3080
#define EGL_TEXTURE_RGBA 0x305e
#define EGL_TEXTURE_TARGET 0x3081
#define EGL_BACK_BUFFER 0x3084
#define GL_BGRA_EXT 0x80e1
#define EGL_LINUX_DMA_BUF_EXT 0x3270
#define EGL_LINUX_DRM_FOURCC_EXT 0x3271
#define EGL_DMA_BUF_PLANE0_FD_EXT 0x3272
#define EGL_DMA_BUF_PLANE0_OFFSET_EXT 0x3273
#define EGL_DMA_BUF_PLANE0_PITCH_EXT 0x3274
#define EGL_DMA_BUF_PLANE1_FD_EXT 0x3275
#define EGL_DMA_BUF_PLANE1_OFFSET_EXT 0x3276
#define EGL_DMA_BUF_PLANE1_PITCH_EXT 0x3277
#define EGL_YUV_COLOR_SPACE_HINT_EXT 0x327b
#define EGL_SAMPLE_RANGE_HINT_EXT 0x327c
#define EGL_YUV_CHROMA_HORIZONTAL_SITING_HINT_EXT 0x327d
#define EGL_YUV_CHROMA_VERTICAL_SITING_HINT_EXT 0x327e
#define EGL_ITU_REC601_EXT 0x327f
#define EGL_ITU_REC709_EXT 0x3280
#define EGL_ITU_REC2020_EXT 0x3281
#define EGL_YUV_FULL_RANGE_EXT 0x3282
#define EGL_YUV_NARROW_RANGE_EXT 0x3283
#define EGL_YUV_CHROMA_SITING_0_EXT 0x3284
#define EGL_YUV_CHROMA_SITING_0_5_EXT 0x3285
#define EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT 0x3443
#define EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT 0x3444
#define EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT 0x3445
#define EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT 0x3446
#define EGL_SURFACE_TYPE 0x3033
#define EGL_RED_SIZE 0x3024
#define EGL_GREEN_SIZE 0x3023
#define EGL_BLUE_SIZE 0x3022
#define EGL_ALPHA_SIZE 0x3021
#define EGL_DEPTH_SIZE 0x3025
#define EGL_STENCIL_SIZE 0x3026
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_WIDTH 0x3057
#define EGL_HEIGHT 0x3056
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_CONTEXT_MINOR_VERSION 0x30fb
#define EGL_OPENGL_ES_API 0x30a0
#define EGL_OPENGL_ES3_BIT 0x0040
#define EGL_PBUFFER_BIT 0x0001
#define EGL_PLATFORM_SURFACELESS_MESA 0x31dd

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_EXTENSIONS 0x1f03
#define GL_RGB 0x1907
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
#define GL_PACK_ROW_LENGTH 0x0d02
#define GL_PACK_SKIP_ROWS 0x0d03
#define GL_PACK_SKIP_PIXELS 0x0d04
#define GL_PACK_ALIGNMENT 0x0d05
#define GL_TEXTURE_IMMUTABLE_FORMAT 0x912fu
#define GL_UNPACK_ALIGNMENT 0x0cf5
#define GL_UNPACK_ROW_LENGTH 0x0cf2
#define GL_UNPACK_SKIP_ROWS 0x0cf3
#define GL_UNPACK_SKIP_PIXELS 0x0cf4
#define GL_UNPACK_IMAGE_HEIGHT 0x806e
#define GL_UNPACK_SKIP_IMAGES 0x806d
#define GL_PIXEL_PACK_BUFFER 0x88eb
#define GL_PIXEL_UNPACK_BUFFER 0x88ec
#define GL_STREAM_READ 0x88e1
#define GL_MAP_READ_BIT 0x0001
#define GL_SYNC_GPU_COMMANDS_COMPLETE 0x9117
#define GL_ALREADY_SIGNALED 0x911a
#define GL_TIMEOUT_EXPIRED 0x911b
#define GL_CONDITION_SATISFIED 0x911c
#define GL_WAIT_FAILED 0x911d
#define GL_SYNC_FLUSH_COMMANDS_BIT 0x00000001
#define GL_TIMEOUT_IGNORED UINT64_C(0xffffffffffffffff)
#define GL_SCISSOR_TEST 0x0c11
#define GL_BLEND 0x0be2
#define GL_DEPTH_TEST 0x0b71
#define GL_STENCIL_TEST 0x0b90
#define GL_CULL_FACE 0x0b44
#define GL_RASTERIZER_DISCARD 0x8c89
#define GL_VIEWPORT 0x0ba2
#define GL_CURRENT_PROGRAM 0x8b8d
#define GL_VERTEX_ARRAY_BINDING 0x85b5
#define GL_ACTIVE_TEXTURE 0x84e0
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_PIXEL_PACK_BUFFER_BINDING 0x88ed
#define GL_NEAREST 0x2600
#define GL_TEXTURE_BASE_LEVEL 0x813c
#define GL_TEXTURE_MAX_LEVEL 0x813d
#define GL_READ_FRAMEBUFFER 0x8ca8
#define GL_DRAW_FRAMEBUFFER 0x8ca9
#define GL_READ_FRAMEBUFFER_BINDING 0x8caa
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8ca6
#define GL_COLOR_CLEAR_VALUE 0x0c22
#define GL_COLOR_WRITEMASK 0x0c23
#define GL_TEXTURE_2D 0x0de1
#define GL_TEXTURE_EXTERNAL_OES 0x8d65
#define GL_TEXTURE0 0x84c0
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812f
#define GL_RGBA8 0x8058
#define GL_FRAMEBUFFER 0x8d40
#define GL_COLOR_ATTACHMENT0 0x8ce0
#define GL_FRAMEBUFFER_COMPLETE 0x8cd5
#define GL_COLOR_BUFFER_BIT 0x00004000
#define GL_VERTEX_SHADER 0x8b31
#define GL_FRAGMENT_SHADER 0x8b30
#define GL_COMPILE_STATUS 0x8b81
#define GL_LINK_STATUS 0x8b82
#define GL_TRIANGLES 0x0004
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83f3
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83f0
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83f1

#define KIKI_GL_ERROR_CAPACITY 512u
#define KIKI_GL_MAX_QUEUED_JOBS 64u
#define KIKI_GL_MAX_QUEUED_BYTES (96u * 1024u * 1024u)
#define KIKI_GL_MAX_SUBMISSION_BYTES (64u * 1024u * 1024u)
#define KIKI_GL_TEXTURE_UNIT_CAPACITY 32u
#define KIKI_GL_VIDEO_TEXTURE_INITIAL_CAPACITY 64u
#define KIKI_GL_EGL_IMAGE_CACHE_CAPACITY 8u
#define KIKI_GL_PENDING_VIDEO_BLIT_CAPACITY 4u
#define KIKI_GL_TEXTURE_STORAGE_CAPACITY 4096u
#define KIKI_GL_TEXTURE_STORAGE_BUCKETS 8192u
#define KIKI_GL_TEXTURE_STORAGE_NONE UINT16_MAX
#define KIKI_GL_BLOB_CACHE_MEM_BUCKETS 512u
#define KIKI_GL_BLOB_CACHE_MAX_MEM_BYTES (32u * 1024u * 1024u)
#define KIKI_GL_BLOB_CACHE_MAX_BLOB_BYTES (4u * 1024u * 1024u)
#define KIKI_GL_BLOB_CACHE_MAX_KEY_BYTES (64u * 1024u)
#define KIKI_GL_BLOB_CACHE_MAX_DISK_FILES 1024u
#define KIKI_GL_BLOB_CACHE_PATH_CAPACITY 1024u
#define KIKI_GL_VAO_SHADOW_CAPACITY 1024u
#define KIKI_GL_VBO_SHADOW_CAPACITY 4096u
#define KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS 32u
#define KIKI_GL_BUFFER_TARGET_SLOTS 12u
#define KIKI_GL_SAFE_MAX_ATTRIB_STRIDE 2048
#define KIKI_GL_PRESENT_STATUS_CAPACITY 1024u
#define KIKI_GL_CAPTURE_PBO_COUNT 3u
#define KIKI_GL_CAPTURE_DRAIN_TIMEOUT_NS UINT64_C(1000000000)
/* Bounded back-pressure when every capture slot is in flight: give the
 * oldest fence half a 120 Hz frame to land before skipping one capture. */
#define KIKI_GL_CAPTURE_STALL_WAIT_NS UINT64_C(4000000)

static KIKI_GL_THREAD_LOCAL char kiki_gl_error_snapshot[
	KIKI_GL_ERROR_CAPACITY];

typedef struct {
	EGLDisplay (*eglGetDisplay)(void *);
	EGLDisplay (*eglGetPlatformDisplay)(EGLenum, void *, const EGLint *);
	EGLBoolean (*eglInitialize)(EGLDisplay, EGLint *, EGLint *);
	EGLBoolean (*eglBindAPI)(EGLenum);
	EGLBoolean (*eglChooseConfig)(
		EGLDisplay, const EGLint *, EGLConfig *, EGLint, EGLint *);
	EGLContext (*eglCreateContext)(
		EGLDisplay, EGLConfig, EGLContext, const EGLint *);
	EGLSurface (*eglCreatePbufferSurface)(
		EGLDisplay, EGLConfig, const EGLint *);
	EGLBoolean (*eglMakeCurrent)(
		EGLDisplay, EGLSurface, EGLSurface, EGLContext);
	EGLContext (*eglGetCurrentContext)(void);
	EGLSurface (*eglGetCurrentSurface)(EGLint);
	EGLBoolean (*eglDestroySurface)(EGLDisplay, EGLSurface);
	EGLBoolean (*eglDestroyContext)(EGLDisplay, EGLContext);
	EGLBoolean (*eglTerminate)(EGLDisplay);
	EGLint (*eglGetError)(void);
	const char *(*eglQueryString)(EGLDisplay, EGLint);
	EGLProc (*eglGetProcAddress)(const char *);
	EGLBoolean (*eglQueryDisplayAttribEXT)(
		EGLDisplay, EGLint, EGLAttrib *);
	EGLBoolean (*eglQueryDeviceAttribEXT)(
		EGLDeviceEXT, EGLint, EGLAttrib *);
	const char *(*eglQueryDeviceStringEXT)(EGLDeviceEXT, EGLint);
	EGLImageKHR (*eglCreateImageKHR)(
		EGLDisplay, EGLContext, EGLenum, void *, const EGLint *);
	EGLBoolean (*eglDestroyImageKHR)(EGLDisplay, EGLImageKHR);
	EGLSurface (*eglCreatePbufferFromClientBuffer)(
		EGLDisplay, EGLenum, void *, EGLConfig, const EGLint *);
	EGLBoolean (*eglBindTexImage)(EGLDisplay, EGLSurface, EGLint);
	EGLBoolean (*eglReleaseTexImage)(EGLDisplay, EGLSurface, EGLint);
	void (*eglSetBlobCacheFuncsANDROID)(
		EGLDisplay, EGLSetBlobFuncANDROID, EGLGetBlobFuncANDROID);
} kiki_egl_api_t;

typedef struct {
	const GLubyte *(*glGetString)(GLenum);
	void (*glViewport)(GLint, GLint, GLsizei, GLsizei);
	void (*glClearColor)(GLfloat, GLfloat, GLfloat, GLfloat);
	void (*glClear)(GLbitfield);
	GLenum (*glGetError)(void);
	void (*glFinish)(void);
	void (*glFlush)(void);
	void (*glReadPixels)(
		GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
	void (*glGetIntegerv)(GLenum, GLint *);
	void (*glGetFloatv)(GLenum, GLfloat *);
	void (*glGetBooleanv)(GLenum, GLboolean *);
	GLboolean (*glIsEnabled)(GLenum);
	void (*glPixelStorei)(GLenum, GLint);
	void (*glGenBuffers)(GLsizei, GLuint *);
	void (*glDeleteBuffers)(GLsizei, const GLuint *);
	void (*glBindBuffer)(GLenum, GLuint);
	void (*glBufferData)(GLenum, GLsizeiptr, const void *, GLenum);
	void (*glBufferSubData)(GLenum, GLintptr, GLsizeiptr, const void *);
	void *(*glMapBufferRange)(GLenum, GLintptr, GLsizeiptr, GLbitfield);
	GLboolean (*glUnmapBuffer)(GLenum);
	GLsync (*glFenceSync)(GLenum, GLbitfield);
	GLenum (*glClientWaitSync)(GLsync, GLbitfield, GLuint64);
	void (*glWaitSync)(GLsync, GLbitfield, GLuint64);
	void (*glDeleteSync)(GLsync);
	void (*glCopyBufferSubData)(
		GLenum, GLenum, GLintptr, GLintptr, GLsizeiptr);
	void (*glBindBufferBase)(GLenum, GLuint, GLuint);
	void (*glBindBufferRange)(
		GLenum, GLuint, GLuint, GLintptr, GLsizeiptr);
	void (*glGenVertexArrays)(GLsizei, GLuint *);
	void (*glDeleteVertexArrays)(GLsizei, const GLuint *);
	void (*glBindVertexArray)(GLuint);
	GLuint (*glCreateShader)(GLenum);
	void (*glDeleteShader)(GLuint);
	void (*glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
	void (*glCompileShader)(GLuint);
	void (*glGetShaderiv)(GLuint, GLenum, GLint *);
	void (*glGetShaderInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
	GLuint (*glCreateProgram)(void);
	void (*glDeleteProgram)(GLuint);
	void (*glAttachShader)(GLuint, GLuint);
	void (*glDetachShader)(GLuint, GLuint);
	void (*glLinkProgram)(GLuint);
	void (*glValidateProgram)(GLuint);
	void (*glGetProgramiv)(GLuint, GLenum, GLint *);
	void (*glGetProgramInfoLog)(GLuint, GLsizei, GLsizei *, GLchar *);
	void (*glUseProgram)(GLuint);
	GLint (*glGetAttribLocation)(GLuint, const GLchar *);
	GLint (*glGetUniformLocation)(GLuint, const GLchar *);
	void (*glBindAttribLocation)(GLuint, GLuint, const GLchar *);
	GLuint (*glGetUniformBlockIndex)(GLuint, const GLchar *);
	void (*glUniformBlockBinding)(GLuint, GLuint, GLuint);
	void (*glVertexAttribPointer)(
		GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
	void (*glVertexAttribIPointer)(
		GLuint, GLint, GLenum, GLsizei, const void *);
	void (*glEnableVertexAttribArray)(GLuint);
	void (*glDisableVertexAttribArray)(GLuint);
	void (*glGetVertexAttribiv)(GLuint, GLenum, GLint *);
	void (*glGetVertexAttribPointerv)(GLuint, GLenum, void **);
	void (*glGetBufferParameteriv)(GLenum, GLenum, GLint *);
	void (*glVertexAttribDivisor)(GLuint, GLuint);
	void (*glVertexAttrib4f)(
		GLuint, GLfloat, GLfloat, GLfloat, GLfloat);
	void (*glVertexAttribI4ui)(
		GLuint, GLuint, GLuint, GLuint, GLuint);
	void (*glUniform1i)(GLint, GLint);
	void (*glUniform2i)(GLint, GLint, GLint);
	void (*glUniform3i)(GLint, GLint, GLint, GLint);
	void (*glUniform4i)(GLint, GLint, GLint, GLint, GLint);
	void (*glUniform1f)(GLint, GLfloat);
	void (*glUniform2f)(GLint, GLfloat, GLfloat);
	void (*glUniform3f)(GLint, GLfloat, GLfloat, GLfloat);
	void (*glUniform4f)(GLint, GLfloat, GLfloat, GLfloat, GLfloat);
	void (*glUniform1ui)(GLint, GLuint);
	void (*glUniform1iv)(GLint, GLsizei, const GLint *);
	void (*glUniform1uiv)(GLint, GLsizei, const GLuint *);
	void (*glUniform2iv)(GLint, GLsizei, const GLint *);
	void (*glUniform1fv)(GLint, GLsizei, const GLfloat *);
	void (*glUniform2fv)(GLint, GLsizei, const GLfloat *);
	void (*glUniform3fv)(GLint, GLsizei, const GLfloat *);
	void (*glUniform4fv)(GLint, GLsizei, const GLfloat *);
	void (*glUniformMatrix3fv)(
		GLint, GLsizei, GLboolean, const GLfloat *);
	void (*glUniformMatrix4fv)(GLint, GLsizei, GLboolean, const GLfloat *);
	void (*glDrawArrays)(GLenum, GLint, GLsizei);
	void (*glDrawElements)(GLenum, GLsizei, GLenum, const void *);
	void (*glDrawRangeElements)(
		GLenum, GLuint, GLuint, GLsizei, GLenum, const void *);
	void (*glDrawArraysInstanced)(GLenum, GLint, GLsizei, GLsizei);
	void (*glDrawElementsInstanced)(
		GLenum, GLsizei, GLenum, const void *, GLsizei);
	void (*glDrawBuffers)(GLsizei, const GLenum *);
	void (*glEnable)(GLenum);
	void (*glDisable)(GLenum);
	void (*glBlendFunc)(GLenum, GLenum);
	void (*glBlendFuncSeparate)(GLenum, GLenum, GLenum, GLenum);
	void (*glBlendEquation)(GLenum);
	void (*glBlendEquationSeparate)(GLenum, GLenum);
	void (*glBlendColor)(GLfloat, GLfloat, GLfloat, GLfloat);
	void (*glStencilFunc)(GLenum, GLint, GLuint);
	void (*glStencilOp)(GLenum, GLenum, GLenum);
	void (*glStencilMask)(GLuint);
	void (*glDepthFunc)(GLenum);
	void (*glDepthMask)(GLboolean);
	void (*glDepthRangef)(GLfloat, GLfloat);
	void (*glCullFace)(GLenum);
	void (*glColorMask)(GLboolean, GLboolean, GLboolean, GLboolean);
	void (*glFrontFace)(GLenum);
	void (*glPolygonOffset)(GLfloat, GLfloat);
	void (*glClearDepthf)(GLfloat);
	void (*glClearStencil)(GLint);
	void (*glScissor)(GLint, GLint, GLsizei, GLsizei);
	void (*glLineWidth)(GLfloat);
	void (*glGenTextures)(GLsizei, GLuint *);
	void (*glDeleteTextures)(GLsizei, const GLuint *);
	void (*glActiveTexture)(GLenum);
	void (*glBindTexture)(GLenum, GLuint);
	void (*glTexImage2D)(
		GLenum, GLint, GLint, GLsizei, GLsizei, GLint,
		GLenum, GLenum, const void *);
	void (*glTexSubImage2D)(
		GLenum, GLint, GLint, GLint, GLsizei, GLsizei,
		GLenum, GLenum, const void *);
	void (*glTexImage3D)(
		GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint,
		GLenum, GLenum, const void *);
	void (*glTexSubImage3D)(
		GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei,
		GLenum, GLenum, const void *);
	void (*glTexStorage2D)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
	void (*glTexStorage3D)(
		GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei);
	void (*glTexStorage3DMultisample)(
		GLenum, GLsizei, GLenum, GLsizei, GLsizei, GLsizei, GLboolean);
	void (*glTexParameteri)(GLenum, GLenum, GLint);
	void (*glTexParameterf)(GLenum, GLenum, GLfloat);
	void (*glGetTexParameteriv)(GLenum, GLenum, GLint *);
	void (*glCompressedTexImage2D)(
		GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei,
		const void *);
	void (*glCompressedTexSubImage2D)(
		GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum,
		GLsizei, const void *);
	void (*glCompressedTexImage3D)(
		GLenum, GLint, GLenum, GLsizei, GLsizei, GLsizei, GLint,
		GLsizei, const void *);
	void (*glCompressedTexSubImage3D)(
		GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei, GLsizei,
		GLenum, GLsizei, const void *);
	void (*glGenFramebuffers)(GLsizei, GLuint *);
	void (*glDeleteFramebuffers)(GLsizei, const GLuint *);
	void (*glBindFramebuffer)(GLenum, GLuint);
	void (*glFramebufferTexture2D)(
		GLenum, GLenum, GLenum, GLuint, GLint);
	void (*glFramebufferTextureLayer)(
		GLenum, GLenum, GLuint, GLint, GLint);
	void (*glFramebufferTexture2DMultisampleEXT)(
		GLenum, GLenum, GLenum, GLuint, GLint, GLsizei);
	void (*glFramebufferRenderbuffer)(
		GLenum, GLenum, GLenum, GLuint);
	GLenum (*glCheckFramebufferStatus)(GLenum);
	void (*glGenRenderbuffers)(GLsizei, GLuint *);
	void (*glDeleteRenderbuffers)(GLsizei, const GLuint *);
	void (*glBindRenderbuffer)(GLenum, GLuint);
	void (*glRenderbufferStorage)(
		GLenum, GLenum, GLsizei, GLsizei);
	void (*glGenerateMipmap)(GLenum);
	void (*glReadBuffer)(GLenum);
	void (*glInvalidateFramebuffer)(GLenum, GLsizei, const GLenum *);
	void (*glClearBufferfv)(GLenum, GLint, const GLfloat *);
	void (*glBlitFramebuffer)(
		GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint,
		GLbitfield, GLenum);
	void (*glEGLImageTargetTexture2DOES)(GLenum, EGLImageKHR);
} kiki_gl_api_t;

typedef struct kiki_gl_job {
	struct kiki_gl_job *next;
	uint8_t *commands;
	size_t command_bytes;
	kiki_video_frame_view_t *retained_video_views;
	size_t retained_video_count;
	size_t retained_video_cursor;
	size_t submitted_present_count;
	size_t executed_present_count;
	uint64_t first_submitted_present;
	uint64_t required_submitted_present;
	uint64_t enqueued_us;
	uint64_t admission_us;
	uint64_t capture_epoch;
	size_t queue_depth;
	int page_flip_fallback;
	int synchronous;
	int done;
	int result;
	uint8_t *reply;
	size_t reply_bytes;
} kiki_gl_job_t;

typedef struct {
	uint64_t count;
	uint64_t total_us;
	uint64_t max_us;
} kiki_gl_timing_t;

typedef struct {
	uint64_t started_us;
	uint64_t capture_skips;
	uint64_t fence_timeouts;
	kiki_gl_timing_t idle, admission, queue, replay, capture, readback, upload;
} kiki_gl_work_profile_t;

/* Wire ops are below 0x1000; the last slot collects anything larger. */
#define KIKI_GL_OP_PROFILE_SLOTS 0x1000u

typedef struct {
	uint64_t commands[KIKI_GL_OP_PROFILE_SLOTS];
	uint64_t bytes[KIKI_GL_OP_PROFILE_SLOTS];
} kiki_gl_op_profile_t;

typedef struct {
	uint8_t valid;
	uint32_t enabled_mask;
	uint32_t vbo_backed_mask;
	uint32_t uncertain_mask;
	GLuint ebo;
	uint64_t ebo_gen;
	GLuint attrib_vbo[KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS];
	uint64_t attrib_vbo_gen[KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS];
} kiki_gl_vao_shadow_t;

typedef struct {
	uint64_t generation;
	uint8_t backed;
} kiki_gl_vbo_shadow_t;

typedef struct {
	void *native_handle;
	uint64_t surface_id;
	EGLImageKHR image;
	uint64_t last_used;
} kiki_gl_egl_image_cache_entry_t;

#if defined(__linux__) || defined(__APPLE__)
typedef struct {
	GLsync fence;
	EGLImageKHR image;
	kiki_video_frame_view_t view;
	uint64_t seq;
	int active;
} kiki_gl_pending_video_blit_t;
#endif

typedef struct {
	GLuint fbo;
	GLenum attachment;
	GLuint texture;
} kiki_gl_fbo_tex_attachment_t;

typedef struct {
	GLuint texture;
	void *bound_native_owner;
	void (*release_bound_native)(void *owner);
	EGLImageKHR active_image;
} kiki_gl_deferred_native_texture_t;

typedef struct {
	GLuint texture;
	uint8_t decoded;
	uint8_t native_copy;
	uint8_t native_egl_bound;
	uint8_t trace_seen;
	uint8_t trace_last_hit;
	uint32_t storage_width;
	uint32_t storage_height;
	GLint storage_internal_format;
	uint64_t last_sequence;
	uint32_t trace_stream_cookie;
	uint32_t trace_requested_width;
	uint32_t trace_requested_height;
	uint64_t trace_last_report_us;
	uint64_t trace_requests;
	uint64_t trace_hits;
	uint64_t trace_misses;
	EGLImageKHR native_image;
	EGLImageKHR bound_egl_image;
	kiki_gl_egl_image_cache_entry_t
		egl_image_cache[KIKI_GL_EGL_IMAGE_CACHE_CAPACITY];
	uint64_t egl_image_cache_clock;
	void *bound_native_owner;
	void (*release_bound_native)(void *owner);
} kiki_gl_video_texture_t;

typedef struct {
	GLenum target;
	GLint level;
	GLuint texture;
	GLsizei width;
	GLsizei height;
	GLint internal_format;
	GLenum format;
	GLenum type;
	uint16_t entry_next;
	uint16_t tex_next;
	uint8_t used;
	uint8_t undefined;
	uint8_t immutable;
	uint8_t compressed_native;
	uint8_t generated_rgba_mips;
} kiki_gl_texture_storage_t;

typedef struct {
	uint64_t sequence;
	uint8_t succeeded;
	uint8_t terminal_failure;
} kiki_gl_present_status_t;

#define KIKI_GL_DISPLAY_COUNT 2u

typedef struct {
	kiki_display_d3d11_t *desired;
	uint64_t sync_gen;
	uint64_t applied_gen;
	int last_ok;
	/* GL-worker-thread-private state for zero-copy D3D11 shared display. */
	kiki_display_d3d11_t *active;
	EGLImageKHR images[KIKI_DISPLAY_D3D11_SLOT_COUNT];
	GLuint textures[KIKI_DISPLAY_D3D11_SLOT_COUNT];
	GLuint fbos[KIKI_DISPLAY_D3D11_SLOT_COUNT];
	GLsync fences[KIKI_DISPLAY_D3D11_SLOT_COUNT];
	int gl_ready;
} kiki_gl_shared_display_t;

struct kiki_gl_renderer {
	kiki_gl_renderer_config_t config;
	void *libegl;
	void *libgles;
	kiki_egl_api_t egl;
	kiki_gl_api_t gl;
	EGLDisplay display;
	EGLConfig egl_config;
	EGLContext context;
	EGLSurface surface;
	void *native_video_device;
	void *d3d11_device;
	int d3d11_display_share_supported;
	host_mutex_t display_share_api_lock;
	atomic_uint_least64_t display_share_sync_gen;
	uint64_t applied_display_share_gen;
	int worker_busy;
	kiki_gl_shared_display_t shared_displays[KIKI_GL_DISPLAY_COUNT];
#if defined(__linux__)
	char *drm_render_node;
	GLuint video_external_texture;
	int dmabuf_video_available;
#endif
#if defined(__APPLE__)
	GLuint video_rect_texture;
	GLint video_size_location;
	int iosurface_video_available;
	/* VideoToolbox recycles a small CVPixelBuffer pool, so the same IOSurfaces
	 * recur. Cache their pbuffers instead of rebuilding one per frame, and
	 * retain each surface so the GPU cannot read freed memory. */
	struct {
		void *surface;
		EGLSurface pbuffer;
	} iosurface_cache[KIKI_GL_IOSURFACE_CACHE_CAPACITY];
	uint32_t iosurface_cache_next;
#endif
#if defined(__linux__) || defined(__APPLE__)
	EGLContext video_context;
	EGLSurface video_surface;
	GLuint video_program;
	GLuint video_vertex_shader;
	GLuint video_fragment_shader;
	GLuint video_framebuffer;
	GLuint video_vertex_array;
	GLint video_sampler_location;
#endif
	host_thread_t *thread;
	host_mutex_t lock;
	host_cond_t worker_cond;
	host_cond_t client_cond;
	int worker_waiting;
	uint32_t queue_full_waiters;
	uint32_t client_waiters;
	int synchronization_initialized;
	int starting;
	int initialized;
	int failed;
	int stopping;
	kiki_gl_job_t *queue_head;
	kiki_gl_job_t *queue_tail;
	size_t queued_jobs;
	size_t queued_bytes;
	uint8_t *capture_rgba;
	uint8_t *capture_rgb;
	size_t capture_pixels;
	uint8_t *secondary_rgba;
	uint8_t *secondary_rgb;
	size_t secondary_pixels;
	uint8_t secondary_first_published;
	GLuint secondary_capture_pbos[KIKI_GL_CAPTURE_PBO_COUNT];
	GLsync secondary_capture_pbo_fences[KIKI_GL_CAPTURE_PBO_COUNT];
	uint64_t secondary_capture_pbo_presented_us[KIKI_GL_CAPTURE_PBO_COUNT];
	uint64_t secondary_capture_pbo_epoch[KIKI_GL_CAPTURE_PBO_COUNT];
	uint32_t secondary_capture_pbo_width[KIKI_GL_CAPTURE_PBO_COUNT];
	uint32_t secondary_capture_pbo_height[KIKI_GL_CAPTURE_PBO_COUNT];
	uint8_t secondary_capture_pbo_ready[KIKI_GL_CAPTURE_PBO_COUNT];
	uint32_t secondary_capture_pbo_next;
	uint32_t secondary_capture_pbo_count;
	size_t secondary_capture_pbo_bytes;
	GLuint capture_pbos[KIKI_GL_CAPTURE_PBO_COUNT];
	GLsync capture_pbo_fences[KIKI_GL_CAPTURE_PBO_COUNT];
	uint64_t capture_pbo_presented_us[KIKI_GL_CAPTURE_PBO_COUNT];
	uint64_t capture_pbo_sequence[KIKI_GL_CAPTURE_PBO_COUNT];
	uint64_t capture_pbo_epoch[KIKI_GL_CAPTURE_PBO_COUNT];
	uint8_t capture_pbo_ready[KIKI_GL_CAPTURE_PBO_COUNT];
	uint32_t capture_pbo_next;
	uint32_t capture_pbo_count;
	uint8_t capture_first_published;
	size_t capture_pbo_bytes;
	atomic_uint_least64_t capture_epoch;
	uint64_t drain_captures_request_gen;
	uint64_t drain_captures_applied_gen;
	atomic_int test_fail_next_capture_pbo_map;
	atomic_int test_fail_next_capture_pbo_unmap;
	atomic_uint test_capture_poll_timeouts;
	GLint unpack_alignment;
	GLint unpack_row_length;
	GLint unpack_skip_rows;
	GLint unpack_skip_pixels;
	GLint unpack_image_height;
	GLint unpack_skip_images;
	GLuint pixel_pack_buffer;
	GLuint pixel_unpack_buffer;
	GLuint array_buffer;
	GLuint buffer_bindings[KIKI_GL_BUFFER_TARGET_SLOTS];
	uint8_t buffer_binding_uncertain[KIKI_GL_BUFFER_TARGET_SLOTS];
	GLuint current_vao;
	int current_vao_tracked;
	int context_es31;
	int draw_guard_always;
	int draw_guard_log;
	GLint max_vertex_attribs;
	uint64_t vbo_next_generation;
	kiki_gl_vao_shadow_t *vao_shadow;
	kiki_gl_vbo_shadow_t *vbo_shadow;
	uint8_t *draw_guard_zeros;
	size_t draw_guard_zeros_cap;
	GLenum pending_guest_errors[16];
	uint32_t pending_guest_error_head;
	uint32_t pending_guest_error_count;
	GLuint draw_framebuffer;
	GLuint read_framebuffer;
	GLuint last_scene_framebuffer;
	GLuint bound_textures[KIKI_GL_TEXTURE_UNIT_CAPACITY];
	uint32_t active_texture_unit;
	kiki_gl_texture_storage_t
		texture_storage[KIKI_GL_TEXTURE_STORAGE_CAPACITY];
	uint16_t texture_storage_entry_buckets[KIKI_GL_TEXTURE_STORAGE_BUCKETS];
	uint16_t texture_storage_tex_buckets[KIKI_GL_TEXTURE_STORAGE_BUCKETS];
	uint16_t texture_storage_allocated;
	uint16_t texture_storage_free_head;
	uint16_t texture_storage_live_count;
	int has_s3tc_dxt1;
	int has_s3tc_dxt5;
	int display_initialized;
	int blob_cache_attached;
	char *shader_cache_dir;
	GLuint scratch_framebuffer;
	GLuint bc_demote_program;
	GLuint bc_demote_vao;
	GLint bc_demote_tex_location;
	GLint bc_demote_lod_location;
	/* Diagnostic: recent bind ops (kind 1=VAO, 2=element-array buffer,
	 * 3=other buffer), dumped when a glDrawElements is seen with no element
	 * buffer bound -- to trace where the element-buffer<->VAO association is
	 * lost in the replay. Zero I/O per bind; dumped only on the rare suspect. */
	struct { uint16_t kind; uint32_t id; uint32_t aux; } bind_ring[48];
	uint32_t bind_ring_head;
	kiki_gl_video_texture_t *video_textures;
	uint32_t video_texture_capacity;
	kiki_gl_fbo_tex_attachment_t *fbo_tex_attachments;
	size_t fbo_tex_attachment_count;
	size_t fbo_tex_attachment_capacity;
	kiki_gl_deferred_native_texture_t *deferred_native_textures;
	size_t deferred_native_texture_count;
	size_t deferred_native_texture_capacity;
	int fbo_attachment_tracking_uncertain;
#if defined(_WIN32)
	kiki_video_d3d11_fitter_t *video_fitter;
#endif
#if defined(__linux__) || defined(__APPLE__)
	kiki_gl_pending_video_blit_t
		pending_video_blits[KIKI_GL_PENDING_VIDEO_BLIT_CAPACITY];
	uint32_t pending_video_blit_count;
	uint64_t pending_video_blit_seq;
#endif
	uint8_t *video_scale_scratch;
	size_t video_scale_scratch_capacity;
	uint32_t *video_scale_row_cache;
	size_t video_scale_row_cache_capacity;
	/* Exact outcomes prevent success N+1 from hiding a failed present N.
	 * If an unusually deep queue overwrites a slot before its fallback runs,
	 * lookup fails closed and the fallback captures instead of being skipped. */
	kiki_gl_present_status_t
		present_status[KIKI_GL_PRESENT_STATUS_CAPACITY];
	char error[KIKI_GL_ERROR_CAPACITY];
	atomic_uint_least64_t submitted_batches;
	atomic_uint_least64_t submitted_bytes;
	atomic_uint_least64_t submitted_presents;
	atomic_uint_least64_t processed_commands;
	atomic_uint_least64_t presents;
	atomic_uint_least64_t captured_frames;
	atomic_uint_least64_t dropped_submissions;
	atomic_uint_least64_t gl_errors;
	atomic_uint_least64_t video_uploads;
	atomic_uint_least64_t video_subimage_uploads;
	atomic_uint_least64_t video_misses;
	atomic_uint_least64_t native_bc_uploads;
	atomic_uint_least64_t shader_cache_hits;
	atomic_uint_least64_t shader_cache_misses;
	atomic_uint_least64_t shader_cache_stores;
	uint64_t link_count;
	uint64_t link_ns_total;
	atomic_uint_least64_t shared_gpu_presents;
	uint64_t main_presents;
	uint64_t window_presents;
	uint64_t present_last_us;
	uint64_t present_last_count;
	uint64_t boot_trace_last_present_us;
	uint32_t boot_trace_remaining_frames;
	atomic_int boot_present_trace;
	int video_request_trace;
	int work_profile;
	kiki_gl_work_profile_t work;
	size_t work_queue_depth_max;
	/* KIKI_GL_OP_PROFILE: command counts and payload bytes per op for each
	 * work-profile interval, to size what the guest marshals. NULL when off. */
	kiki_gl_op_profile_t *op_profile;
};

static void renderer_fail(kiki_gl_renderer_t *renderer, const char *message)
{
	if (!renderer)
		return;
	int first_failure = 0;
	host_mutex_lock(&renderer->lock);
	if (!renderer->failed) {
		renderer->failed = 1;
		snprintf(renderer->error, sizeof(renderer->error), "%s",
		         message ? message : "graphics renderer failed");
		first_failure = 1;
	}
	if (renderer->worker_waiting)
		host_cond_signal(&renderer->worker_cond);
	if (renderer->client_waiters)
		host_cond_broadcast(&renderer->client_cond);
	host_mutex_unlock(&renderer->lock);
	if (first_failure)
		GL_DAEMON_LOG("[renderer]", "%s\n",
			message ? message : "graphics renderer failed");
}

static void renderer_record_replay_error(
	kiki_gl_renderer_t *renderer, const char *message)
{
	if (!renderer)
		return;
	int first_error = 0;
	host_mutex_lock(&renderer->lock);
	if (!renderer->error[0]) {
		snprintf(renderer->error, sizeof(renderer->error), "%s",
		         message ? message : "graphics command replay failed");
		first_error = 1;
	}
	host_mutex_unlock(&renderer->lock);
	atomic_fetch_add_explicit(
		&renderer->gl_errors, 1, memory_order_relaxed);
	if (first_error)
		GL_DAEMON_LOG("[renderer]", "%s\n",
			message ? message : "graphics command replay failed");
}

static uint64_t monotonic_microseconds(void)
{
	return host_now_ns() / UINT64_C(1000);
}

static void record_timing(kiki_gl_timing_t *timing, uint64_t elapsed_us)
{
	++timing->count;
	timing->total_us += elapsed_us;
	if (elapsed_us > timing->max_us)
		timing->max_us = elapsed_us;
}

/* Log the interval's totals and its heaviest ops by payload bytes, then
 * restart the counts. Header bytes are not included in per-op payloads. */
static void log_op_profile(kiki_gl_op_profile_t *profile)
{
	uint64_t commands = 0, bytes = 0;
	for (uint32_t slot = 0; slot < KIKI_GL_OP_PROFILE_SLOTS; slot++) {
		commands += profile->commands[slot];
		bytes += profile->bytes[slot];
	}
	GL_DAEMON_LOG("[renderer-ops]",
		"commands=%llu payload_bytes=%llu header_bytes=%llu\n",
		(unsigned long long)commands, (unsigned long long)bytes,
		(unsigned long long)(commands * sizeof(struct gl_msg_header)));
	for (unsigned rank = 0; rank < 10u; rank++) {
		uint32_t top = KIKI_GL_OP_PROFILE_SLOTS;
		for (uint32_t slot = 0; slot < KIKI_GL_OP_PROFILE_SLOTS; slot++)
			if (profile->commands[slot] &&
			    (top == KIKI_GL_OP_PROFILE_SLOTS ||
			     profile->bytes[slot] > profile->bytes[top] ||
			     (profile->bytes[slot] == profile->bytes[top] &&
			      profile->commands[slot] > profile->commands[top])))
				top = slot;
		if (top == KIKI_GL_OP_PROFILE_SLOTS)
			break;
		GL_DAEMON_LOG("[renderer-ops]",
			"op=0x%04x commands=%llu payload_bytes=%llu\n", top,
			(unsigned long long)profile->commands[top],
			(unsigned long long)profile->bytes[top]);
		profile->commands[top] = 0;
		profile->bytes[top] = 0;
	}
	memset(profile, 0, sizeof(*profile));
}

/* Renderer-thread owned. Durations are CPU wall time, not GPU execution
 * queries. Capture is included in replay; readback usually belongs to capture,
 * but explicit pixel reads and the shutdown drain also contribute. */
static void log_work_profile(kiki_gl_renderer_t *renderer, int final)
{
	if (!renderer->work_profile || !renderer->work.started_us)
		return;
	uint64_t now = monotonic_microseconds();
	uint64_t interval = now - renderer->work.started_us;
	if (!final && interval < UINT64_C(1000000))
		return;
	GL_DAEMON_LOG("[renderer-work]",
		"interval_us=%llu final=%d queue_depth_max=%llu "
		"capture_skips=%llu fence_timeouts=%llu\n",
		(unsigned long long)interval, final,
		(unsigned long long)renderer->work_queue_depth_max,
		(unsigned long long)renderer->work.capture_skips,
		(unsigned long long)renderer->work.fence_timeouts);
#define LOG_TIMING(field) \
	GL_DAEMON_LOG("[renderer-work]", \
		"phase=" #field " count=%llu total_us=%llu max_us=%llu\n", \
		(unsigned long long)renderer->work.field.count, \
		(unsigned long long)renderer->work.field.total_us, \
		(unsigned long long)renderer->work.field.max_us)
	LOG_TIMING(idle);
	LOG_TIMING(admission);
	LOG_TIMING(queue);
	LOG_TIMING(replay);
	LOG_TIMING(capture);
	LOG_TIMING(readback);
	LOG_TIMING(upload);
#undef LOG_TIMING
	if (renderer->config.video_manager) {
		kiki_video_manager_stats_t video;
		kiki_video_manager_get_stats(renderer->config.video_manager, &video);
		GL_DAEMON_LOG("[video-store]",
			"bytes=%llu budget=%u slots=%u capacity=%u unread=%u "
			"slot_evictions=%llu budget_evictions=%llu unread_evictions=%llu\n",
			(unsigned long long)video.frame_store_bytes,
			video.max_frame_store_bytes, video.frame_slots_used,
			video.max_frame_slots, video.unread_frames,
			(unsigned long long)video.slot_evictions,
			(unsigned long long)video.budget_evictions,
			(unsigned long long)video.unread_evictions);
	}
	if (renderer->op_profile)
		log_op_profile(renderer->op_profile);
	memset(&renderer->work, 0, sizeof(renderer->work));
	renderer->work.started_us = now;
	renderer->work_queue_depth_max = 0;
}

static void timed_read_pixels(kiki_gl_renderer_t *renderer,
	GLint x, GLint y, GLsizei width, GLsizei height,
	GLenum format, GLenum type, void *pixels)
{
	uint64_t started = renderer->work_profile ? monotonic_microseconds() : 0;
	renderer->gl.glReadPixels(x, y, width, height, format, type, pixels);
	if (renderer->work_profile)
		record_timing(&renderer->work.readback,
			monotonic_microseconds() - started);
}

static void renderer_trace_video_request(
	kiki_gl_renderer_t *renderer, kiki_gl_video_texture_t *state,
	GLuint texture,
	const struct gl_payload_tex_image_2d_video_stream *request,
	kiki_video_status_t result, const kiki_video_frame_view_t *view)
{
	if (!renderer->video_request_trace || !state || !request)
		return;
	uint64_t now = monotonic_microseconds();
	int hit = result == KIKI_VIDEO_STATUS_OK;
	int changed = !state->trace_seen || state->trace_last_hit != hit ||
		state->trace_stream_cookie != request->stream_cookie ||
		state->trace_requested_width !=
			(uint32_t)request->requested_width ||
		state->trace_requested_height !=
			(uint32_t)request->requested_height;
	state->trace_seen = 1;
	state->trace_last_hit = (uint8_t)hit;
	state->trace_stream_cookie = request->stream_cookie;
	state->trace_requested_width = (uint32_t)request->requested_width;
	state->trace_requested_height = (uint32_t)request->requested_height;
	state->trace_requests++;
	if (hit) {
		state->trace_hits++;
	} else {
		state->trace_misses++;
	}
	if (!changed && now - state->trace_last_report_us < 1000000ull)
		return;
	GL_DAEMON_LOG(
		"[video-request]",
		"texture=%u unit=%u stream=%u token=%u requested=%dx%d "
		"lookup=%s status=%d frame=%ux%u kind=%u sequence=%llu new=%u "
		"requests=%llu hits=%llu misses=%llu\n",
		texture, renderer->active_texture_unit, request->stream_cookie,
		request->token, request->requested_width,
		request->requested_height, hit ? "hit" : "miss", (int)result,
		hit && view ? view->width : 0u, hit && view ? view->height : 0u,
		hit && view ? view->frame_kind : 0u,
		(unsigned long long)(hit && view ? view->sequence : 0),
		(unsigned)(hit && view &&
			(!state->decoded || state->last_sequence != view->sequence)),
		(unsigned long long)state->trace_requests,
		(unsigned long long)state->trace_hits,
		(unsigned long long)state->trace_misses);
	state->trace_last_report_us = now;
}

static void renderer_log_present_fps(
	kiki_gl_renderer_t *renderer, uint32_t read_fbo)
{
	uint64_t now = monotonic_microseconds();
	if (!renderer->present_last_us) {
		renderer->present_last_us = now;
		renderer->present_last_count = renderer->main_presents;
		return;
	}
	uint64_t elapsed = now - renderer->present_last_us;
	if (elapsed < 1000000ull)
		return;
	uint64_t delta =
		renderer->main_presents - renderer->present_last_count;
	double fps = elapsed
		? (double)delta * 1000000.0 / (double)elapsed : 0.0;
	GL_DAEMON_LOG(
		"[renderer]",
		"present fps=%.1f total=%llu window=%llu last_fbo=%u\n",
		fps,
		(unsigned long long)renderer->main_presents,
		(unsigned long long)renderer->window_presents,
		read_fbo);
	if (renderer->config.emit_host_graphics_stats)
		(void)kiki_run_log_stats_printf(
			"graphics_stats.log",
			"[present] fps=%.1f total=%llu window=%llu last_fbo=%u\n",
			fps,
			(unsigned long long)renderer->main_presents,
			(unsigned long long)renderer->window_presents,
			read_fbo);
	renderer->present_last_us = now;
	renderer->present_last_count = renderer->main_presents;
}

static void *module_symbol(void *module, const char *name)
{
#if defined(_WIN32)
	return module ? (void *)GetProcAddress((HMODULE)module, name) : NULL;
#else
	return module ? dlsym(module, name) : NULL;
#endif
}

static void close_module(void *module)
{
#if defined(_WIN32)
	if (module)
		FreeLibrary((HMODULE)module);
#else
	if (module)
		dlclose(module);
#endif
}

#if defined(_WIN32)
static HMODULE load_library_long_path(const wchar_t *path)
{
	if (!path)
		return NULL;
	size_t length = wcslen(path);
	if (length < MAX_PATH || wcsncmp(path, L"\\\\?\\", 4u) == 0)
		return LoadLibraryExW(path, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	const wchar_t *prefix = L"\\\\?\\";
	size_t skip = 0;
	if (wcsncmp(path, L"\\\\", 2u) == 0) {
		prefix = L"\\\\?\\UNC\\";
		skip = 2u;
	}
	size_t prefix_length = wcslen(prefix);
	if (length - skip > SIZE_MAX / sizeof(wchar_t) - prefix_length - 1u)
		return NULL;
	wchar_t *extended = (wchar_t *)malloc(
		(prefix_length + length - skip + 1u) * sizeof(wchar_t));
	if (!extended)
		return NULL;
	memcpy(extended, prefix, prefix_length * sizeof(wchar_t));
	memcpy(
		extended + prefix_length, path + skip,
		(length - skip + 1u) * sizeof(wchar_t));
	HMODULE module = LoadLibraryExW(
		extended, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	free(extended);
	return module;
}

static void *open_sibling_module(const wchar_t *name)
{
	HMODULE owner = NULL;
	if (!GetModuleHandleExW(
	        GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	        (LPCWSTR)(const void *)&kiki_gl_renderer_create, &owner))
		return NULL;
	DWORD capacity = 512u;
	wchar_t *path = NULL;
	for (;;) {
		wchar_t *larger = (wchar_t *)realloc(
			path, (size_t)capacity * sizeof(wchar_t));
		if (!larger) {
			free(path);
			return NULL;
		}
		path = larger;
		SetLastError(ERROR_SUCCESS);
		DWORD copied = GetModuleFileNameW(owner, path, capacity);
		if (!copied) {
			free(path);
			return NULL;
		}
		if (copied < capacity - 1u &&
		    GetLastError() != ERROR_INSUFFICIENT_BUFFER)
			break;
		if (capacity >= 32768u) {
			free(path);
			return NULL;
		}
		capacity *= 2u;
		if (capacity > 32768u)
			capacity = 32768u;
	}
	wchar_t *separator = wcsrchr(path, L'\\');
	if (!separator)
		separator = wcsrchr(path, L'/');
	if (!separator)
	{
		free(path);
		return NULL;
	}
	separator[1] = '\0';
	size_t directory_length = wcslen(path);
	size_t name_length = wcslen(name);
	if (directory_length > SIZE_MAX - name_length - 1u ||
	    directory_length + name_length + 1u > SIZE_MAX / sizeof(wchar_t)) {
		free(path);
		return NULL;
	}
	wchar_t *complete = (wchar_t *)realloc(
		path, (directory_length + name_length + 1u) * sizeof(wchar_t));
	if (!complete) {
		free(path);
		return NULL;
	}
	memcpy(
		complete + directory_length, name,
		(name_length + 1u) * sizeof(wchar_t));
	HMODULE module = load_library_long_path(complete);
	free(complete);
	return (void *)module;
}
#elif defined(__APPLE__)
static void *open_sibling_module(const char *name)
{
	Dl_info information;
	const char *separator;
	size_t directory_bytes;
	size_t name_bytes;
	char *path;
	void *module;

	if (!name || dladdr((const void *)(uintptr_t)&kiki_gl_renderer_create,
		&information) == 0 || !information.dli_fname) {
		return NULL;
	}
	separator = strrchr(information.dli_fname, '/');
	if (!separator) {
		return NULL;
	}
	directory_bytes = (size_t)(separator - information.dli_fname) + 1u;
	name_bytes = strlen(name) + 1u;
	if (directory_bytes > SIZE_MAX - name_bytes) {
		return NULL;
	}
	path = (char *)malloc(directory_bytes + name_bytes);
	if (!path) {
		return NULL;
	}
	memcpy(path, information.dli_fname, directory_bytes);
	memcpy(path + directory_bytes, name, name_bytes);
	module = dlopen(path, RTLD_NOW | RTLD_LOCAL);
	free(path);
	return module;
}
#endif

#if defined(_MSC_VER)
/* GetProcAddress exposes data pointers although these symbols are functions. */
#pragma warning(push)
#pragma warning(disable: 4152)
#endif

static int load_modules(kiki_gl_renderer_t *renderer)
{
#if defined(_WIN32)
	renderer->libgles = open_sibling_module(L"libGLESv2.dll");
	renderer->libegl = open_sibling_module(L"libEGL.dll");
#elif defined(__APPLE__)
	renderer->libgles = open_sibling_module("libGLESv2.dylib");
	renderer->libegl = open_sibling_module("libEGL.dylib");
	if (!renderer->libgles) {
		renderer->libgles = dlopen("libGLESv2.dylib", RTLD_NOW | RTLD_LOCAL);
	}
	if (!renderer->libegl) {
		renderer->libegl = dlopen("libEGL.dylib", RTLD_NOW | RTLD_LOCAL);
	}
#else
	renderer->libegl = dlopen("libEGL.so.1", RTLD_NOW | RTLD_LOCAL);
	renderer->libgles = dlopen("libGLESv2.so.2", RTLD_NOW | RTLD_LOCAL);
#endif
	if (!renderer->libegl || !renderer->libgles) {
#if defined(_WIN32)
		renderer_fail(renderer,
		              "could not load the private EGL/GLES display backend");
#elif defined(__APPLE__)
		renderer_fail(renderer,
		              "could not load macOS libEGL.dylib and libGLESv2.dylib");
#else
		renderer_fail(renderer,
		              "could not load host libEGL.so.1 and libGLESv2.so.2");
#endif
		return -1;
	}
	return 0;
}

#define LOAD_EGL(name) do { \
	renderer->egl.name = (void *)module_symbol(renderer->libegl, #name); \
	if (!renderer->egl.name) { \
		renderer_fail(renderer, "the EGL backend is missing " #name); \
		return -1; \
	} \
} while (0)

static int load_egl(kiki_gl_renderer_t *renderer)
{
	LOAD_EGL(eglGetDisplay);
	renderer->egl.eglGetPlatformDisplay =
		(void *)module_symbol(renderer->libegl, "eglGetPlatformDisplay");
	LOAD_EGL(eglInitialize);
	LOAD_EGL(eglBindAPI);
	LOAD_EGL(eglChooseConfig);
	LOAD_EGL(eglCreateContext);
	LOAD_EGL(eglCreatePbufferSurface);
	LOAD_EGL(eglMakeCurrent);
	LOAD_EGL(eglGetCurrentContext);
	LOAD_EGL(eglGetCurrentSurface);
	LOAD_EGL(eglDestroySurface);
	LOAD_EGL(eglDestroyContext);
	LOAD_EGL(eglTerminate);
	LOAD_EGL(eglGetError);
	LOAD_EGL(eglQueryString);
	LOAD_EGL(eglGetProcAddress);
	renderer->egl.eglQueryDisplayAttribEXT =
		(void *)renderer->egl.eglGetProcAddress("eglQueryDisplayAttribEXT");
	renderer->egl.eglQueryDeviceAttribEXT =
		(void *)renderer->egl.eglGetProcAddress("eglQueryDeviceAttribEXT");
	renderer->egl.eglQueryDeviceStringEXT =
		(void *)renderer->egl.eglGetProcAddress("eglQueryDeviceStringEXT");
	renderer->egl.eglCreateImageKHR =
		(void *)renderer->egl.eglGetProcAddress("eglCreateImageKHR");
	renderer->egl.eglDestroyImageKHR =
		(void *)renderer->egl.eglGetProcAddress("eglDestroyImageKHR");
	renderer->egl.eglCreatePbufferFromClientBuffer =
		(void *)renderer->egl.eglGetProcAddress(
			"eglCreatePbufferFromClientBuffer");
	renderer->egl.eglBindTexImage =
		(void *)renderer->egl.eglGetProcAddress("eglBindTexImage");
	renderer->egl.eglReleaseTexImage =
		(void *)renderer->egl.eglGetProcAddress("eglReleaseTexImage");
	renderer->egl.eglSetBlobCacheFuncsANDROID =
		(void *)renderer->egl.eglGetProcAddress(
			"eglSetBlobCacheFuncsANDROID");
	return 0;
}

#undef LOAD_EGL

static void *gl_symbol(kiki_gl_renderer_t *renderer, const char *name)
{
	void *symbol = module_symbol(renderer->libgles, name);
	if (!symbol && renderer->egl.eglGetProcAddress)
		symbol = (void *)renderer->egl.eglGetProcAddress(name);
	return symbol;
}

#define LOAD_GL(name) do { \
	renderer->gl.name = (void *)gl_symbol(renderer, #name); \
	if (!renderer->gl.name) { \
		renderer_fail(renderer, "the GLES backend is missing " #name); \
		return -1; \
	} \
} while (0)

static int load_gl(kiki_gl_renderer_t *renderer)
{
	LOAD_GL(glGetString);
	LOAD_GL(glViewport);
	LOAD_GL(glClearColor);
	LOAD_GL(glClear);
	LOAD_GL(glGetError);
	LOAD_GL(glFinish);
	LOAD_GL(glFlush);
	LOAD_GL(glReadPixels);
	LOAD_GL(glGetIntegerv);
	LOAD_GL(glGetFloatv);
	LOAD_GL(glGetBooleanv);
	LOAD_GL(glIsEnabled);
	LOAD_GL(glPixelStorei);
	LOAD_GL(glGenBuffers);
	LOAD_GL(glDeleteBuffers);
	LOAD_GL(glBindBuffer);
	LOAD_GL(glBufferData);
	LOAD_GL(glBufferSubData);
	renderer->gl.glMapBufferRange =
		(void *)gl_symbol(renderer, "glMapBufferRange");
	renderer->gl.glUnmapBuffer =
		(void *)gl_symbol(renderer, "glUnmapBuffer");
	renderer->gl.glFenceSync =
		(void *)gl_symbol(renderer, "glFenceSync");
	renderer->gl.glClientWaitSync =
		(void *)gl_symbol(renderer, "glClientWaitSync");
	renderer->gl.glWaitSync =
		(void *)gl_symbol(renderer, "glWaitSync");
	renderer->gl.glDeleteSync =
		(void *)gl_symbol(renderer, "glDeleteSync");
	LOAD_GL(glCopyBufferSubData);
	LOAD_GL(glBindBufferBase);
	LOAD_GL(glBindBufferRange);
	LOAD_GL(glGenVertexArrays);
	LOAD_GL(glDeleteVertexArrays);
	LOAD_GL(glBindVertexArray);
	LOAD_GL(glCreateShader);
	LOAD_GL(glDeleteShader);
	LOAD_GL(glShaderSource);
	LOAD_GL(glCompileShader);
	LOAD_GL(glGetShaderiv);
	LOAD_GL(glGetShaderInfoLog);
	LOAD_GL(glCreateProgram);
	LOAD_GL(glDeleteProgram);
	LOAD_GL(glAttachShader);
	LOAD_GL(glDetachShader);
	LOAD_GL(glLinkProgram);
	LOAD_GL(glValidateProgram);
	LOAD_GL(glGetProgramiv);
	LOAD_GL(glGetProgramInfoLog);
	LOAD_GL(glUseProgram);
	LOAD_GL(glGetAttribLocation);
	LOAD_GL(glGetUniformLocation);
	LOAD_GL(glBindAttribLocation);
	LOAD_GL(glGetUniformBlockIndex);
	LOAD_GL(glUniformBlockBinding);
	LOAD_GL(glVertexAttribPointer);
	LOAD_GL(glVertexAttribIPointer);
	LOAD_GL(glEnableVertexAttribArray);
	LOAD_GL(glDisableVertexAttribArray);
	renderer->gl.glGetVertexAttribiv =
		(void *)gl_symbol(renderer, "glGetVertexAttribiv");
	renderer->gl.glGetVertexAttribPointerv =
		(void *)gl_symbol(renderer, "glGetVertexAttribPointerv");
	renderer->gl.glGetBufferParameteriv =
		(void *)gl_symbol(renderer, "glGetBufferParameteriv");
	LOAD_GL(glVertexAttribDivisor);
	LOAD_GL(glVertexAttrib4f);
	LOAD_GL(glVertexAttribI4ui);
	LOAD_GL(glUniform1i);
	LOAD_GL(glUniform2i);
	LOAD_GL(glUniform3i);
	LOAD_GL(glUniform4i);
	LOAD_GL(glUniform1f);
	LOAD_GL(glUniform2f);
	LOAD_GL(glUniform3f);
	LOAD_GL(glUniform4f);
	LOAD_GL(glUniform1ui);
	LOAD_GL(glUniform1iv);
	LOAD_GL(glUniform1uiv);
	LOAD_GL(glUniform2iv);
	LOAD_GL(glUniform1fv);
	LOAD_GL(glUniform2fv);
	LOAD_GL(glUniform3fv);
	LOAD_GL(glUniform4fv);
	LOAD_GL(glUniformMatrix3fv);
	LOAD_GL(glUniformMatrix4fv);
	LOAD_GL(glDrawArrays);
	LOAD_GL(glDrawElements);
	LOAD_GL(glDrawRangeElements);
	LOAD_GL(glDrawArraysInstanced);
	LOAD_GL(glDrawElementsInstanced);
	LOAD_GL(glDrawBuffers);
	LOAD_GL(glEnable);
	LOAD_GL(glDisable);
	LOAD_GL(glBlendFunc);
	LOAD_GL(glBlendFuncSeparate);
	LOAD_GL(glBlendEquation);
	LOAD_GL(glBlendEquationSeparate);
	LOAD_GL(glBlendColor);
	LOAD_GL(glStencilFunc);
	LOAD_GL(glStencilOp);
	LOAD_GL(glStencilMask);
	LOAD_GL(glDepthFunc);
	LOAD_GL(glDepthMask);
	LOAD_GL(glDepthRangef);
	LOAD_GL(glCullFace);
	LOAD_GL(glColorMask);
	LOAD_GL(glFrontFace);
	LOAD_GL(glPolygonOffset);
	LOAD_GL(glClearDepthf);
	LOAD_GL(glClearStencil);
	LOAD_GL(glScissor);
	LOAD_GL(glLineWidth);
	LOAD_GL(glGenTextures);
	LOAD_GL(glDeleteTextures);
	LOAD_GL(glActiveTexture);
	LOAD_GL(glBindTexture);
	LOAD_GL(glTexImage2D);
	LOAD_GL(glTexSubImage2D);
	LOAD_GL(glTexImage3D);
	LOAD_GL(glTexSubImage3D);
	LOAD_GL(glTexStorage2D);
	LOAD_GL(glTexStorage3D);
	renderer->gl.glTexStorage3DMultisample =
		(void *)gl_symbol(renderer, "glTexStorage3DMultisample");
	LOAD_GL(glTexParameteri);
	LOAD_GL(glTexParameterf);
	LOAD_GL(glGetTexParameteriv);
	LOAD_GL(glCompressedTexImage2D);
	LOAD_GL(glCompressedTexSubImage2D);
	LOAD_GL(glCompressedTexImage3D);
	LOAD_GL(glCompressedTexSubImage3D);
	LOAD_GL(glGenFramebuffers);
	LOAD_GL(glDeleteFramebuffers);
	LOAD_GL(glBindFramebuffer);
	LOAD_GL(glFramebufferTexture2D);
	LOAD_GL(glFramebufferTextureLayer);
	renderer->gl.glFramebufferTexture2DMultisampleEXT =
		(void *)gl_symbol(renderer, "glFramebufferTexture2DMultisampleEXT");
	LOAD_GL(glFramebufferRenderbuffer);
	LOAD_GL(glCheckFramebufferStatus);
	LOAD_GL(glGenRenderbuffers);
	LOAD_GL(glDeleteRenderbuffers);
	LOAD_GL(glBindRenderbuffer);
	LOAD_GL(glRenderbufferStorage);
	LOAD_GL(glGenerateMipmap);
	LOAD_GL(glReadBuffer);
	LOAD_GL(glInvalidateFramebuffer);
	LOAD_GL(glClearBufferfv);
	LOAD_GL(glBlitFramebuffer);
	renderer->gl.glEGLImageTargetTexture2DOES =
		(void *)gl_symbol(renderer, "glEGLImageTargetTexture2DOES");
	return 0;
}

#undef LOAD_GL

#if defined(_MSC_VER)
#pragma warning(pop)
#endif

static int has_extension(const char *extensions, const char *name)
{
	size_t name_bytes;
	const char *match;

	if (!extensions || !name || !name[0])
		return 0;
	name_bytes = strlen(name);
	match = extensions;
	while ((match = strstr(match, name)) != NULL) {
		if ((match == extensions || match[-1] == ' ') &&
			(match[name_bytes] == '\0' || match[name_bytes] == ' '))
			return 1;
		match += name_bytes;
	}
	return 0;
}

#if defined(__linux__) || defined(__APPLE__)
static GLuint compile_video_shader(kiki_gl_renderer_t *renderer, GLenum type,
	const char *source)
{
	GLuint shader;
	GLint compiled = GL_FALSE;

	shader = renderer->gl.glCreateShader(type);
	if (!shader) {
		return 0;
	}
	renderer->gl.glShaderSource(shader, 1, &source, NULL);
	renderer->gl.glCompileShader(shader);
	renderer->gl.glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
	if (compiled != GL_TRUE) {
		renderer->gl.glDeleteShader(shader);
		return 0;
	}
	return shader;
}
#endif

#if defined(__linux__)
static void delete_dmabuf_video_gl_objects(kiki_gl_renderer_t *renderer)
{
	if (renderer->video_external_texture) {
		renderer->gl.glDeleteTextures(1, &renderer->video_external_texture);
	}
	if (renderer->video_framebuffer) {
		renderer->gl.glDeleteFramebuffers(1, &renderer->video_framebuffer);
	}
	if (renderer->video_vertex_array) {
		renderer->gl.glDeleteVertexArrays(1, &renderer->video_vertex_array);
	}
	if (renderer->video_program) {
		renderer->gl.glDeleteProgram(renderer->video_program);
	}
	if (renderer->video_vertex_shader) {
		renderer->gl.glDeleteShader(renderer->video_vertex_shader);
	}
	if (renderer->video_fragment_shader) {
		renderer->gl.glDeleteShader(renderer->video_fragment_shader);
	}
	renderer->video_external_texture = 0;
	renderer->video_framebuffer = 0;
	renderer->video_vertex_array = 0;
	renderer->video_program = 0;
	renderer->video_vertex_shader = 0;
	renderer->video_fragment_shader = 0;
}

static void destroy_dmabuf_video(kiki_gl_renderer_t *renderer)
{
	if (renderer->video_context != EGL_NO_CONTEXT &&
		renderer->video_surface != EGL_NO_SURFACE) {
		if (renderer->egl.eglMakeCurrent(renderer->display,
			renderer->video_surface, renderer->video_surface,
			renderer->video_context)) {
			delete_dmabuf_video_gl_objects(renderer);
			renderer->gl.glFinish();
		}
		(void)renderer->egl.eglMakeCurrent(renderer->display,
			renderer->surface, renderer->surface, renderer->context);
	}
	if (renderer->video_surface != EGL_NO_SURFACE) {
		(void)renderer->egl.eglDestroySurface(
			renderer->display, renderer->video_surface);
	}
	if (renderer->video_context != EGL_NO_CONTEXT) {
		(void)renderer->egl.eglDestroyContext(
			renderer->display, renderer->video_context);
	}
	renderer->video_surface = EGL_NO_SURFACE;
	renderer->video_context = EGL_NO_CONTEXT;
	renderer->dmabuf_video_available = 0;
}

static int initialize_dmabuf_video(kiki_gl_renderer_t *renderer)
{
	static const char vertex_source[] =
		"#version 300 es\n"
		"out vec2 video_uv;\n"
		"void main() {\n"
		"  vec2 p = gl_VertexID == 0 ? vec2(-1.0, -1.0) :\n"
		"           (gl_VertexID == 1 ? vec2(3.0, -1.0) : vec2(-1.0, 3.0));\n"
		"  gl_Position = vec4(p, 0.0, 1.0);\n"
		"  video_uv = p * 0.5 + 0.5;\n"
		"}\n";
	static const char fragment_source[] =
		"#version 300 es\n"
		"#extension GL_OES_EGL_image_external_essl3 : require\n"
		"precision highp float;\n"
		"uniform samplerExternalOES video_frame;\n"
		"in vec2 video_uv;\n"
		"out vec4 output_color;\n"
		"void main() { output_color = texture(video_frame, video_uv); }\n";
	const char *egl_extensions;
	const char *gl_extensions;
	const char *device_extensions;
	const char *render_node;
	EGLAttrib egl_device = 0;
	EGLContext saved_context;
	EGLSurface saved_draw;
	EGLSurface saved_read;
	const EGLint context_attributes[] = {
		EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE,
	};
	const EGLint surface_attributes[] = {
		EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE,
	};
	GLint linked = GL_FALSE;
	int current = 0;

	if (!renderer->config.video_manager ||
		!renderer->egl.eglQueryDisplayAttribEXT ||
		!renderer->egl.eglQueryDeviceStringEXT ||
		!renderer->egl.eglCreateImageKHR ||
		!renderer->egl.eglDestroyImageKHR ||
		!renderer->gl.glEGLImageTargetTexture2DOES) {
		return -1;
	}
	egl_extensions = renderer->egl.eglQueryString(
		renderer->display, EGL_EXTENSIONS);
	gl_extensions = (const char *)renderer->gl.glGetString(GL_EXTENSIONS);
	if (!has_extension(egl_extensions, "EGL_EXT_image_dma_buf_import") ||
		!has_extension(egl_extensions,
			"EGL_EXT_image_dma_buf_import_modifiers") ||
		!has_extension(gl_extensions, "GL_OES_EGL_image_external") ||
		!has_extension(gl_extensions,
			"GL_OES_EGL_image_external_essl3") ||
		!renderer->egl.eglQueryDisplayAttribEXT(
			renderer->display, EGL_DEVICE_EXT, &egl_device) || !egl_device) {
		return -1;
	}
	device_extensions = renderer->egl.eglQueryDeviceStringEXT(
		(EGLDeviceEXT)egl_device, EGL_EXTENSIONS);
	if (!has_extension(device_extensions, "EGL_EXT_device_drm_render_node")) {
		return -1;
	}
	render_node = renderer->egl.eglQueryDeviceStringEXT(
		(EGLDeviceEXT)egl_device, EGL_DRM_RENDER_NODE_FILE_EXT);
	if (!render_node || !render_node[0]) {
		return -1;
	}
	renderer->drm_render_node = (char *)malloc(strlen(render_node) + 1u);
	if (!renderer->drm_render_node) {
		return -1;
	}
	strcpy(renderer->drm_render_node, render_node);
	renderer->video_context = renderer->egl.eglCreateContext(
		renderer->display, renderer->egl_config, renderer->context,
		context_attributes);
	if (renderer->video_context == EGL_NO_CONTEXT) {
		goto fail;
	}
	renderer->video_surface = renderer->egl.eglCreatePbufferSurface(
		renderer->display, renderer->egl_config, surface_attributes);
	if (renderer->video_surface == EGL_NO_SURFACE) {
		goto fail;
	}
	saved_context = renderer->egl.eglGetCurrentContext();
	saved_draw = renderer->egl.eglGetCurrentSurface(EGL_DRAW);
	saved_read = renderer->egl.eglGetCurrentSurface(EGL_READ);
	if (!renderer->egl.eglMakeCurrent(renderer->display,
		renderer->video_surface, renderer->video_surface,
		renderer->video_context)) {
		goto fail;
	}
	current = 1;
	renderer->video_vertex_shader = compile_video_shader(
		renderer, GL_VERTEX_SHADER, vertex_source);
	renderer->video_fragment_shader = compile_video_shader(
		renderer, GL_FRAGMENT_SHADER, fragment_source);
	if (!renderer->video_vertex_shader || !renderer->video_fragment_shader) {
		goto fail;
	}
	renderer->video_program = renderer->gl.glCreateProgram();
	if (!renderer->video_program) {
		goto fail;
	}
	renderer->gl.glAttachShader(
		renderer->video_program, renderer->video_vertex_shader);
	renderer->gl.glAttachShader(
		renderer->video_program, renderer->video_fragment_shader);
	renderer->gl.glLinkProgram(renderer->video_program);
	renderer->gl.glGetProgramiv(
		renderer->video_program, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) {
		goto fail;
	}
	renderer->video_sampler_location = renderer->gl.glGetUniformLocation(
		renderer->video_program, "video_frame");
	if (renderer->video_sampler_location < 0) {
		goto fail;
	}
	renderer->gl.glDetachShader(
		renderer->video_program, renderer->video_vertex_shader);
	renderer->gl.glDetachShader(
		renderer->video_program, renderer->video_fragment_shader);
	renderer->gl.glDeleteShader(renderer->video_vertex_shader);
	renderer->gl.glDeleteShader(renderer->video_fragment_shader);
	renderer->video_vertex_shader = 0;
	renderer->video_fragment_shader = 0;
	renderer->gl.glGenFramebuffers(1, &renderer->video_framebuffer);
	renderer->gl.glGenVertexArrays(1, &renderer->video_vertex_array);
	renderer->gl.glGenTextures(1, &renderer->video_external_texture);
	if (!renderer->video_framebuffer || !renderer->video_vertex_array ||
		!renderer->video_external_texture) {
		goto fail;
	}
	renderer->gl.glBindTexture(
		GL_TEXTURE_EXTERNAL_OES, renderer->video_external_texture);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	if (renderer->gl.glGetError() != 0) {
		goto fail;
	}
	renderer->gl.glFinish();
	if (!renderer->egl.eglMakeCurrent(
		renderer->display, saved_draw, saved_read, saved_context)) {
		goto fail;
	}
	current = 0;
	renderer->dmabuf_video_available = 1;
	return 0;

fail:
	if (current) {
		delete_dmabuf_video_gl_objects(renderer);
		renderer->gl.glFinish();
		(void)renderer->egl.eglMakeCurrent(
			renderer->display, saved_draw, saved_read, saved_context);
	}
	if (renderer->video_surface != EGL_NO_SURFACE) {
		(void)renderer->egl.eglDestroySurface(
			renderer->display, renderer->video_surface);
	}
	if (renderer->video_context != EGL_NO_CONTEXT) {
		(void)renderer->egl.eglDestroyContext(
			renderer->display, renderer->video_context);
	}
	renderer->video_surface = EGL_NO_SURFACE;
	renderer->video_context = EGL_NO_CONTEXT;
	free(renderer->drm_render_node);
	renderer->drm_render_node = NULL;
	return -1;
}
#endif

#if defined(__APPLE__)
static void release_iosurface_cache_entry(kiki_gl_renderer_t *renderer,
	uint32_t index)
{
	if (renderer->iosurface_cache[index].pbuffer != EGL_NO_SURFACE) {
		(void)renderer->egl.eglDestroySurface(renderer->display,
			renderer->iosurface_cache[index].pbuffer);
		renderer->iosurface_cache[index].pbuffer = EGL_NO_SURFACE;
	}
	if (renderer->iosurface_cache[index].surface) {
		CFRelease((CFTypeRef)renderer->iosurface_cache[index].surface);
		renderer->iosurface_cache[index].surface = NULL;
	}
}

#if defined(__linux__) || defined(__APPLE__)
static void retire_pending_video_blit_slot(kiki_gl_renderer_t *renderer,
	kiki_gl_pending_video_blit_t *slot);
static void reap_pending_video_blits(kiki_gl_renderer_t *renderer,
	int drain_all);
#endif

static void release_iosurface_cache(kiki_gl_renderer_t *renderer)
{
	uint32_t index;

	for (index = 0; index < KIKI_GL_IOSURFACE_CACHE_CAPACITY; ++index) {
		release_iosurface_cache_entry(renderer, index);
	}
	renderer->iosurface_cache_next = 0;
}

/* Returns the cached pbuffer for this surface, creating and retaining one on a
 * miss. The cache owns a reference for as long as the entry lives. */
static EGLSurface acquire_iosurface_pbuffer(kiki_gl_renderer_t *renderer,
	void *surface, uint32_t width, uint32_t height)
{
	const EGLint attributes[] = {
		EGL_WIDTH, (EGLint)width,
		EGL_HEIGHT, (EGLint)height,
		EGL_IOSURFACE_PLANE_ANGLE, 0,
		EGL_TEXTURE_TARGET, EGL_TEXTURE_RECTANGLE_ANGLE,
		EGL_TEXTURE_INTERNAL_FORMAT_ANGLE, GL_BGRA_EXT,
		EGL_TEXTURE_FORMAT, EGL_TEXTURE_RGBA,
		EGL_TEXTURE_TYPE_ANGLE, GL_UNSIGNED_BYTE,
		EGL_NONE
	};
	EGLSurface pbuffer;
	uint32_t index;

	for (index = 0; index < KIKI_GL_IOSURFACE_CACHE_CAPACITY; ++index) {
		if (renderer->iosurface_cache[index].surface == surface) {
			return renderer->iosurface_cache[index].pbuffer;
		}
	}
	pbuffer = renderer->egl.eglCreatePbufferFromClientBuffer(
		renderer->display, EGL_IOSURFACE_ANGLE, surface,
		renderer->egl_config, attributes);
	if (pbuffer == EGL_NO_SURFACE) {
		return EGL_NO_SURFACE;
	}
	index = renderer->iosurface_cache_next;
	if (renderer->iosurface_cache[index].pbuffer != EGL_NO_SURFACE &&
		renderer->pending_video_blit_count > 0u) {
		reap_pending_video_blits(renderer, 1);
	}
	release_iosurface_cache_entry(renderer, index);
	renderer->iosurface_cache[index].surface = (void *)CFRetain(
		(CFTypeRef)surface);
	renderer->iosurface_cache[index].pbuffer = pbuffer;
	renderer->iosurface_cache_next =
		(index + 1u) % KIKI_GL_IOSURFACE_CACHE_CAPACITY;
	return pbuffer;
}

static void delete_iosurface_video_gl_objects(kiki_gl_renderer_t *renderer)
{
	if (renderer->video_rect_texture) {
		renderer->gl.glDeleteTextures(1, &renderer->video_rect_texture);
	}
	if (renderer->video_framebuffer) {
		renderer->gl.glDeleteFramebuffers(1, &renderer->video_framebuffer);
	}
	if (renderer->video_vertex_array) {
		renderer->gl.glDeleteVertexArrays(1, &renderer->video_vertex_array);
	}
	if (renderer->video_program) {
		renderer->gl.glDeleteProgram(renderer->video_program);
	}
	if (renderer->video_vertex_shader) {
		renderer->gl.glDeleteShader(renderer->video_vertex_shader);
	}
	if (renderer->video_fragment_shader) {
		renderer->gl.glDeleteShader(renderer->video_fragment_shader);
	}
	renderer->video_rect_texture = 0;
	renderer->video_framebuffer = 0;
	renderer->video_vertex_array = 0;
	renderer->video_program = 0;
	renderer->video_vertex_shader = 0;
	renderer->video_fragment_shader = 0;
}

static void destroy_iosurface_video(kiki_gl_renderer_t *renderer)
{
	EGLContext saved_context;
	EGLSurface saved_draw;
	EGLSurface saved_read;

	if (renderer->display == EGL_NO_DISPLAY) {
		return;
	}
	if (renderer->video_context != EGL_NO_CONTEXT) {
		saved_context = renderer->egl.eglGetCurrentContext();
		saved_draw = renderer->egl.eglGetCurrentSurface(EGL_DRAW);
		saved_read = renderer->egl.eglGetCurrentSurface(EGL_READ);
		if (renderer->egl.eglMakeCurrent(renderer->display,
			renderer->video_surface, renderer->video_surface,
			renderer->video_context)) {
			delete_iosurface_video_gl_objects(renderer);
			renderer->gl.glFinish();
			(void)renderer->egl.eglMakeCurrent(
				renderer->display, saved_draw, saved_read, saved_context);
		}
	}
	release_iosurface_cache(renderer);
	if (renderer->video_surface != EGL_NO_SURFACE) {
		(void)renderer->egl.eglDestroySurface(
			renderer->display, renderer->video_surface);
	}
	if (renderer->video_context != EGL_NO_CONTEXT) {
		(void)renderer->egl.eglDestroyContext(
			renderer->display, renderer->video_context);
	}
	renderer->video_surface = EGL_NO_SURFACE;
	renderer->video_context = EGL_NO_CONTEXT;
	renderer->iosurface_video_available = 0;
}

/* ANGLE only accepts IOSurfaces as GL_TEXTURE_RECTANGLE_ANGLE, which the
 * guest's own sampler2D shaders cannot read. Bind the surface to a private
 * rectangle texture and blit it into the guest's 2D texture, mirroring the
 * Linux DMA-BUF path. */
static int initialize_iosurface_video(kiki_gl_renderer_t *renderer)
{
	static const char vertex_source[] =
		"#version 300 es\n"
		"out vec2 video_uv;\n"
		"void main() {\n"
		"  vec2 p = gl_VertexID == 0 ? vec2(-1.0, -1.0) :\n"
		"           (gl_VertexID == 1 ? vec2(3.0, -1.0) : vec2(-1.0, 3.0));\n"
		"  gl_Position = vec4(p, 0.0, 1.0);\n"
		"  video_uv = p * 0.5 + 0.5;\n"
		"}\n";
	/* ':enable' rather than ':require' — this ANGLE rejects the require form
	 * even though it accepts sampler2DRect. Rectangle samplers take texel
	 * coordinates, so scale the unit uv by the frame size. */
	static const char fragment_source[] =
		"#version 300 es\n"
		"#extension GL_ANGLE_texture_rectangle : enable\n"
		"precision highp float;\n"
		"uniform sampler2DRect video_frame;\n"
		"uniform vec2 video_size;\n"
		"in vec2 video_uv;\n"
		"out vec4 output_color;\n"
		"void main() {\n"
		"  output_color = texture(video_frame, video_uv * video_size);\n"
		"}\n";
	const char *gl_extensions;
	EGLContext saved_context;
	EGLSurface saved_draw;
	EGLSurface saved_read;
	const EGLint context_attributes[] = {
		EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE,
	};
	const EGLint surface_attributes[] = {
		EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE,
	};
	GLint linked = GL_FALSE;
	int current = 0;

	if (!renderer->config.video_manager ||
		!renderer->egl.eglCreatePbufferFromClientBuffer ||
		!renderer->egl.eglBindTexImage ||
		!renderer->egl.eglReleaseTexImage) {
		return -1;
	}
	renderer->video_context = renderer->egl.eglCreateContext(
		renderer->display, renderer->egl_config, renderer->context,
		context_attributes);
	if (renderer->video_context == EGL_NO_CONTEXT) {
		goto fail;
	}
	renderer->video_surface = renderer->egl.eglCreatePbufferSurface(
		renderer->display, renderer->egl_config, surface_attributes);
	if (renderer->video_surface == EGL_NO_SURFACE) {
		goto fail;
	}
	saved_context = renderer->egl.eglGetCurrentContext();
	saved_draw = renderer->egl.eglGetCurrentSurface(EGL_DRAW);
	saved_read = renderer->egl.eglGetCurrentSurface(EGL_READ);
	if (!renderer->egl.eglMakeCurrent(renderer->display,
		renderer->video_surface, renderer->video_surface,
		renderer->video_context)) {
		goto fail;
	}
	current = 1;
	gl_extensions = (const char *)renderer->gl.glGetString(GL_EXTENSIONS);
	if (!has_extension(gl_extensions, "GL_ANGLE_texture_rectangle")) {
		goto fail;
	}
	renderer->video_vertex_shader = compile_video_shader(
		renderer, GL_VERTEX_SHADER, vertex_source);
	renderer->video_fragment_shader = compile_video_shader(
		renderer, GL_FRAGMENT_SHADER, fragment_source);
	if (!renderer->video_vertex_shader || !renderer->video_fragment_shader) {
		goto fail;
	}
	renderer->video_program = renderer->gl.glCreateProgram();
	if (!renderer->video_program) {
		goto fail;
	}
	renderer->gl.glAttachShader(
		renderer->video_program, renderer->video_vertex_shader);
	renderer->gl.glAttachShader(
		renderer->video_program, renderer->video_fragment_shader);
	renderer->gl.glLinkProgram(renderer->video_program);
	renderer->gl.glGetProgramiv(
		renderer->video_program, GL_LINK_STATUS, &linked);
	if (linked != GL_TRUE) {
		goto fail;
	}
	renderer->video_sampler_location = renderer->gl.glGetUniformLocation(
		renderer->video_program, "video_frame");
	renderer->video_size_location = renderer->gl.glGetUniformLocation(
		renderer->video_program, "video_size");
	if (renderer->video_sampler_location < 0 ||
		renderer->video_size_location < 0) {
		goto fail;
	}
	renderer->gl.glDetachShader(
		renderer->video_program, renderer->video_vertex_shader);
	renderer->gl.glDetachShader(
		renderer->video_program, renderer->video_fragment_shader);
	renderer->gl.glDeleteShader(renderer->video_vertex_shader);
	renderer->gl.glDeleteShader(renderer->video_fragment_shader);
	renderer->video_vertex_shader = 0;
	renderer->video_fragment_shader = 0;
	renderer->gl.glGenFramebuffers(1, &renderer->video_framebuffer);
	renderer->gl.glGenVertexArrays(1, &renderer->video_vertex_array);
	renderer->gl.glGenTextures(1, &renderer->video_rect_texture);
	if (!renderer->video_framebuffer || !renderer->video_vertex_array ||
		!renderer->video_rect_texture) {
		goto fail;
	}
	renderer->gl.glBindTexture(
		GL_TEXTURE_RECTANGLE_ANGLE, renderer->video_rect_texture);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_RECTANGLE_ANGLE, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_RECTANGLE_ANGLE, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_RECTANGLE_ANGLE, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	renderer->gl.glTexParameteri(
		GL_TEXTURE_RECTANGLE_ANGLE, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	if (renderer->gl.glGetError() != 0) {
		goto fail;
	}
	renderer->gl.glFinish();
	if (!renderer->egl.eglMakeCurrent(
		renderer->display, saved_draw, saved_read, saved_context)) {
		goto fail;
	}
	current = 0;
	renderer->iosurface_video_available = 1;
	return 0;

fail:
	if (current) {
		delete_iosurface_video_gl_objects(renderer);
		renderer->gl.glFinish();
		(void)renderer->egl.eglMakeCurrent(
			renderer->display, saved_draw, saved_read, saved_context);
	}
	if (renderer->video_surface != EGL_NO_SURFACE) {
		(void)renderer->egl.eglDestroySurface(
			renderer->display, renderer->video_surface);
	}
	if (renderer->video_context != EGL_NO_CONTEXT) {
		(void)renderer->egl.eglDestroyContext(
			renderer->display, renderer->video_context);
	}
	renderer->video_surface = EGL_NO_SURFACE;
	renderer->video_context = EGL_NO_CONTEXT;
	return -1;
}
#endif

static void provide_native_video_device(kiki_gl_renderer_t *renderer)
{
#if defined(_WIN32)
	const char *extensions;
	EGLAttrib egl_device = 0;
	EGLAttrib d3d11_device = 0;

	if (!renderer->egl.eglQueryDisplayAttribEXT ||
		!renderer->egl.eglQueryDeviceAttribEXT ||
		!renderer->egl.eglCreateImageKHR ||
		!renderer->egl.eglDestroyImageKHR ||
		!renderer->gl.glEGLImageTargetTexture2DOES)
		return;
	extensions = renderer->egl.eglQueryString(
		renderer->display, EGL_EXTENSIONS);
	if (!has_extension(extensions, "EGL_ANGLE_image_d3d11_texture"))
		return;
	if (!renderer->egl.eglQueryDisplayAttribEXT(
			renderer->display, EGL_DEVICE_EXT, &egl_device) ||
		!egl_device ||
		!renderer->egl.eglQueryDeviceAttribEXT(
			(EGLDeviceEXT)egl_device, EGL_D3D11_DEVICE_ANGLE,
			&d3d11_device) || !d3d11_device)
		return;
	kiki_display_d3d11_retain_device((void *)d3d11_device);
	host_mutex_lock(&renderer->lock);
	void *prev_d3d11 = renderer->d3d11_device;
	renderer->d3d11_device = (void *)d3d11_device;
	renderer->d3d11_display_share_supported =
		renderer->gl.glBlitFramebuffer != NULL ? 1 : 0;
	host_mutex_unlock(&renderer->lock);
	if (prev_d3d11)
		kiki_display_d3d11_release_device(prev_d3d11);
	/* Use the existing software decoder for host-independent diagnostics
	 * and driver workarounds, without changing the rendering backend or
	 * disabling zero-copy D3D11 display sharing. */
	if (kiki_diagnostic_getenv("KIKI_VIDEO_FORCE_SOFTWARE") || !renderer->config.video_manager)
		return;
	renderer->native_video_device = (void *)d3d11_device;
	(void)kiki_video_manager_set_graphics_device(
		renderer->config.video_manager,
		KIKI_VIDEO_GRAPHICS_DEVICE_D3D11, (void *)d3d11_device);
#elif defined(__linux__)
	if (kiki_diagnostic_getenv("KIKI_VIDEO_FORCE_SOFTWARE"))
		return;
	if (!renderer->config.video_manager ||
		!renderer->dmabuf_video_available || !renderer->drm_render_node) {
		return;
	}
	renderer->native_video_device = renderer->drm_render_node;
	(void)kiki_video_manager_set_graphics_device(
		renderer->config.video_manager,
		KIKI_VIDEO_GRAPHICS_DEVICE_DRM_RENDER_NODE,
		renderer->drm_render_node);
#elif defined(__APPLE__)
	if (kiki_diagnostic_getenv("KIKI_VIDEO_FORCE_SOFTWARE"))
		return;
	if (!renderer->config.video_manager ||
		!renderer->iosurface_video_available ||
		!renderer->egl.eglCreatePbufferFromClientBuffer ||
		!renderer->egl.eglBindTexImage ||
		!renderer->egl.eglReleaseTexImage ||
		!renderer->egl.eglQueryString ||
		!has_extension(renderer->egl.eglQueryString(renderer->display,
			EGL_EXTENSIONS), "EGL_ANGLE_iosurface_client_buffer")) {
		return;
	}
	renderer->native_video_device = (void *)renderer->display;
	(void)kiki_video_manager_set_graphics_device(
		renderer->config.video_manager,
		KIKI_VIDEO_GRAPHICS_DEVICE_IOSURFACE, NULL);
#else
	(void)renderer;
#endif
}

static void record_submitted_present_result(
	kiki_gl_renderer_t *renderer, uint64_t sequence, int succeeded);
static void record_submitted_present_terminal_failure(
	kiki_gl_renderer_t *renderer, uint64_t sequence);
static int drain_capture_pbo(kiki_gl_renderer_t *renderer);
static void release_capture_pbos(kiki_gl_renderer_t *renderer);
static void poll_secondary_capture_pbos(kiki_gl_renderer_t *renderer);
static int drain_secondary_capture_pbo(kiki_gl_renderer_t *renderer);
static void release_secondary_capture_pbos(kiki_gl_renderer_t *renderer);
static int capture_present_shared_gpu_display(
	kiki_gl_renderer_t *renderer, uint32_t display_index,
	const struct gl_payload_present *present,
	uint64_t submitted_sequence, uint64_t presented_us);
static void save_pending_guest_errors(kiki_gl_renderer_t *renderer);
static GLenum drain_internal_gl_errors(kiki_gl_renderer_t *renderer);

static void release_display_shared_gl(kiki_gl_renderer_t *renderer);
static void apply_display_shared_change(kiki_gl_renderer_t *renderer);

#define KIKI_GL_BLOB_FILE_MAGIC UINT32_C(0x424c424b)
#define KIKI_GL_BLOB_FILE_VERSION UINT32_C(1)

typedef struct {
	uint32_t magic;
	uint32_t version;
	uint32_t key_size;
	uint32_t value_size;
	uint32_t checksum;
} kiki_gl_blob_file_header_t;

typedef struct kiki_gl_blob_entry {
	uint8_t *key;
	uint32_t key_size;
	uint8_t *value;
	uint32_t value_size;
	uint32_t hash;
	struct kiki_gl_blob_entry *next;
} kiki_gl_blob_entry_t;

typedef struct {
#if defined(_WIN32)
	SRWLOCK lock;
#else
	pthread_mutex_t lock;
#endif
	char dir[KIKI_GL_BLOB_CACHE_PATH_CAPACITY];
	EGLDisplay registered_display;
	uint32_t active_users;
	struct {
		EGLDisplay display;
		uint32_t users;
	} display_refs[8];
	uint32_t disk_file_count;
	uint32_t disk_in_flight;
	uint32_t disk_file_count_known;
	uint64_t tmp_sequence;
	size_t mem_bytes;
	kiki_gl_blob_entry_t *buckets[KIKI_GL_BLOB_CACHE_MEM_BUCKETS];
} kiki_gl_blob_cache_t;

static KIKI_GL_THREAD_LOCAL kiki_gl_renderer_t *kiki_blob_cache_tls_renderer;

static kiki_gl_blob_cache_t kiki_gl_blob_cache = {
#if defined(_WIN32)
	.lock = SRWLOCK_INIT,
#else
	.lock = PTHREAD_MUTEX_INITIALIZER,
#endif
	.registered_display = EGL_NO_DISPLAY,
};

static void blob_cache_lock(void)
{
#if defined(_WIN32)
	AcquireSRWLockExclusive(&kiki_gl_blob_cache.lock);
#else
	pthread_mutex_lock(&kiki_gl_blob_cache.lock);
#endif
}

static void blob_cache_unlock(void)
{
#if defined(_WIN32)
	ReleaseSRWLockExclusive(&kiki_gl_blob_cache.lock);
#else
	pthread_mutex_unlock(&kiki_gl_blob_cache.lock);
#endif
}

static uint32_t blob_fnv1a_32(uint32_t seed, const void *data, size_t bytes)
{
	const uint8_t *p = (const uint8_t *)data;
	uint32_t h = seed;
	for (size_t i = 0; i < bytes; ++i) {
		h ^= (uint32_t)p[i];
		h *= UINT32_C(16777619);
	}
	return h;
}

static uint32_t blob_checksum(
	const void *key, size_t key_size, const void *value, size_t value_size)
{
	uint32_t h = UINT32_C(2166136261);
	h = blob_fnv1a_32(h, key, key_size);
	h = blob_fnv1a_32(h, value, value_size);
	return h;
}

static int blob_is_sep(char ch)
{
	return ch == '/' || ch == '\\';
}

/* Compute the first index where a directory component ends past any OS root
 * (POSIX '/', Windows drive 'C:\', UNC '\\server\share\', or '\\?\...'). */
static size_t blob_path_root_prefix_end(const char *path, size_t len)
{
#if defined(_WIN32)
	/* Extended-length prefix: \\?\UNC\server\share\ or \\?\C:\ */
	if (len >= 4u && blob_is_sep(path[0]) && blob_is_sep(path[1]) &&
	    path[2] == '?' && blob_is_sep(path[3])) {
		if (len >= 8u &&
		    (path[4] == 'U' || path[4] == 'u') &&
		    (path[5] == 'N' || path[5] == 'n') &&
		    (path[6] == 'C' || path[6] == 'c') &&
		    blob_is_sep(path[7])) {
			size_t p = 8u;
			while (p < len && !blob_is_sep(path[p])) p++;
			while (p < len && blob_is_sep(path[p])) p++;
			while (p < len && !blob_is_sep(path[p])) p++;
			return p;
		}
		if (len >= 6u && path[5] == ':')
			return 6u;
		return 4u;
	}
	/* Standard UNC root: \\server\share or //server/share */
	if (len >= 2u && blob_is_sep(path[0]) && blob_is_sep(path[1])) {
		size_t p = 2u;
		while (p < len && !blob_is_sep(path[p])) p++;
		while (p < len && blob_is_sep(path[p])) p++;
		while (p < len && !blob_is_sep(path[p])) p++;
		return p;
	}
	/* Drive root: C:\ or C:/ */
	if (len >= 2u && path[1] == ':')
		return 2u;
#endif
	if (len >= 1u && blob_is_sep(path[0]))
		return 1u;
	return 0;
}

static int blob_ensure_directory(const char *path)
{
	if (!path || !path[0])
		return -1;
	kiki_path_metadata_t meta;
	if (kiki_path_stat(path, &meta) == 0)
		return meta.is_directory ? 0 : -1;
	char buf[KIKI_GL_BLOB_CACHE_PATH_CAPACITY];
	size_t len = strlen(path);
	if (len >= sizeof(buf))
		return -1;
	memcpy(buf, path, len + 1u);
	size_t start = blob_path_root_prefix_end(buf, len);
	while (start < len && blob_is_sep(buf[start]))
		start++;
	for (size_t i = start; i <= len; ++i) {
		if (buf[i] != '/' && buf[i] != '\\' && buf[i] != '\0')
			continue;
		if (i == 0)
			continue;
		char saved = buf[i];
		buf[i] = '\0';
		if (kiki_path_mkdir(buf, 0775u) != 0 && errno != EEXIST) {
			kiki_path_metadata_t check;
			if (kiki_path_stat(buf, &check) != 0 || !check.is_directory)
				return -1;
		}
		buf[i] = saved;
	}
	return 0;
}

static FILE *blob_open_exclusive_temp(const char *path_utf8)
{
#if defined(_WIN32)
	wchar_t *extended = kiki_path_windows_extended(path_utf8);
	if (!extended)
		return NULL;
	HANDLE handle = CreateFileW(
		extended, GENERIC_WRITE, 0, NULL, CREATE_NEW,
		FILE_ATTRIBUTE_NORMAL, NULL);
	free(extended);
	if (handle == INVALID_HANDLE_VALUE)
		return NULL;
	int fd = _open_osfhandle((intptr_t)handle, _O_WRONLY | _O_BINARY);
	if (fd < 0) {
		CloseHandle(handle);
		return NULL;
	}
	FILE *file = _fdopen(fd, "wb");
	if (!file) {
		_close(fd);
		return NULL;
	}
	return file;
#else
	int fd = open(path_utf8, O_WRONLY | O_CREAT | O_EXCL, 0644);
	if (fd < 0)
		return NULL;
	FILE *file = fdopen(fd, "wb");
	if (!file) {
		close(fd);
		return NULL;
	}
	return file;
#endif
}

static uint64_t blob_current_pid(void)
{
#if defined(_WIN32)
	return (uint64_t)GetCurrentProcessId();
#else
	return (uint64_t)getpid();
#endif
}

static uint64_t blob_current_tid(void)
{
#if defined(_WIN32)
	return (uint64_t)GetCurrentThreadId();
#else
	return (uint64_t)(uintptr_t)pthread_self();
#endif
}

static void blob_cache_clear_mem_locked(void)
{
	for (size_t i = 0; i < KIKI_GL_BLOB_CACHE_MEM_BUCKETS; ++i) {
		kiki_gl_blob_entry_t *e = kiki_gl_blob_cache.buckets[i];
		while (e) {
			kiki_gl_blob_entry_t *next = e->next;
			free(e->key);
			free(e->value);
			free(e);
			e = next;
		}
		kiki_gl_blob_cache.buckets[i] = NULL;
	}
	kiki_gl_blob_cache.mem_bytes = 0;
}

static kiki_gl_blob_entry_t *blob_cache_find_mem_locked(
	const void *key, uint32_t key_size, uint32_t hash)
{
	kiki_gl_blob_entry_t *e =
		kiki_gl_blob_cache.buckets[hash & (KIKI_GL_BLOB_CACHE_MEM_BUCKETS - 1u)];
	while (e) {
		if (e->hash == hash && e->key_size == key_size &&
		    memcmp(e->key, key, key_size) == 0)
			return e;
		e = e->next;
	}
	return NULL;
}

static void blob_cache_put_mem_locked(
	const void *key, uint32_t key_size,
	const void *value, uint32_t value_size, uint32_t hash)
{
	size_t entry_bytes = (size_t)key_size + (size_t)value_size;
	if (entry_bytes > KIKI_GL_BLOB_CACHE_MAX_MEM_BYTES)
		return;
	kiki_gl_blob_entry_t *existing =
		blob_cache_find_mem_locked(key, key_size, hash);
	if (existing) {
		if (existing->value_size == value_size &&
		    memcmp(existing->value, value, value_size) == 0)
			return;
		size_t next_bytes =
			kiki_gl_blob_cache.mem_bytes - existing->value_size + value_size;
		if (next_bytes <= KIKI_GL_BLOB_CACHE_MAX_MEM_BYTES) {
			uint8_t *copy = (uint8_t *)malloc(value_size);
			if (!copy)
				return;
			memcpy(copy, value, value_size);
			kiki_gl_blob_cache.mem_bytes = next_bytes;
			free(existing->value);
			existing->value = copy;
			existing->value_size = value_size;
			return;
		}
		blob_cache_clear_mem_locked();
	}
	if (kiki_gl_blob_cache.mem_bytes + entry_bytes >
	    KIKI_GL_BLOB_CACHE_MAX_MEM_BYTES)
		blob_cache_clear_mem_locked();
	kiki_gl_blob_entry_t *entry =
		(kiki_gl_blob_entry_t *)calloc(1, sizeof(*entry));
	uint8_t *key_copy = (uint8_t *)malloc(key_size);
	uint8_t *value_copy = (uint8_t *)malloc(value_size);
	if (!entry || !key_copy || !value_copy) {
		free(entry);
		free(key_copy);
		free(value_copy);
		return;
	}
	memcpy(key_copy, key, key_size);
	memcpy(value_copy, value, value_size);
	entry->key = key_copy;
	entry->key_size = key_size;
	entry->value = value_copy;
	entry->value_size = value_size;
	entry->hash = hash;
	size_t bucket = hash & (KIKI_GL_BLOB_CACHE_MEM_BUCKETS - 1u);
	entry->next = kiki_gl_blob_cache.buckets[bucket];
	kiki_gl_blob_cache.buckets[bucket] = entry;
	kiki_gl_blob_cache.mem_bytes += entry_bytes;
}

static uint32_t blob_count_disk_files(const char *dir)
{
	kiki_path_directory_t *handle = NULL;
	if (kiki_path_directory_open(dir, &handle) != 0)
		return 0;
	uint32_t count = 0;
	char name[256];
	uint8_t type = 0;
	while (kiki_path_directory_next(handle, name, sizeof(name), &type) > 0) {
		size_t nlen = strlen(name);
		if (nlen > 5u && strcmp(name + nlen - 5u, ".blob") == 0)
			count++;
	}
	kiki_path_directory_close(handle);
	return count;
}

static EGLsizeiANDROID blob_cache_get(
	const void *key, EGLsizeiANDROID key_size,
	void *value, EGLsizeiANDROID value_size)
{
	if (!key || key_size <= 0 || value_size < 0 ||
	    (uint64_t)key_size > KIKI_GL_BLOB_CACHE_MAX_KEY_BYTES)
		return 0;
	uint32_t ksize = (uint32_t)key_size;
	uint32_t hash = blob_fnv1a_32(UINT32_C(2166136261), key, ksize);

	kiki_gl_renderer_t *owner = kiki_blob_cache_tls_renderer;
	char dir_copy[KIKI_GL_BLOB_CACHE_PATH_CAPACITY];
	blob_cache_lock();
	if (!kiki_gl_blob_cache.active_users || !kiki_gl_blob_cache.dir[0] ||
	    (owner && !owner->blob_cache_attached)) {
		blob_cache_unlock();
		return 0;
	}
	kiki_gl_blob_entry_t *cached =
		blob_cache_find_mem_locked(key, ksize, hash);
	if (cached) {
		EGLsizeiANDROID result = (EGLsizeiANDROID)cached->value_size;
		if (value && value_size >= result)
			memcpy(value, cached->value, cached->value_size);
		if (owner)
			atomic_fetch_add_explicit(
				&owner->shader_cache_hits, 1, memory_order_relaxed);
		blob_cache_unlock();
		return result;
	}
	snprintf(dir_copy, sizeof(dir_copy), "%s", kiki_gl_blob_cache.dir);
	blob_cache_unlock();

	char hex[KIKI_SHA256_HEX_CAPACITY];
	kiki_sha256_hex(key, ksize, hex);
	char path[KIKI_GL_BLOB_CACHE_PATH_CAPACITY + 96u];
	int written = snprintf(path, sizeof(path), "%s/%s.blob", dir_copy, hex);
	if (written < 0 || (size_t)written >= sizeof(path))
		return 0;

	FILE *file = kiki_path_fopen(path, "rb");
	if (!file) {
		if (owner)
			atomic_fetch_add_explicit(
				&owner->shader_cache_misses, 1, memory_order_relaxed);
		return 0;
	}
	kiki_gl_blob_file_header_t header;
	int valid = fread(&header, sizeof(header), 1, file) == 1 &&
		header.magic == KIKI_GL_BLOB_FILE_MAGIC &&
		header.version == KIKI_GL_BLOB_FILE_VERSION &&
		header.key_size == ksize &&
		header.value_size > 0 &&
		header.value_size <= KIKI_GL_BLOB_CACHE_MAX_BLOB_BYTES;
	uint8_t *stored_key = NULL;
	uint8_t *stored_value = NULL;
	if (valid) {
		stored_key = (uint8_t *)malloc(ksize);
		stored_value = (uint8_t *)malloc(header.value_size);
		valid = stored_key && stored_value &&
			fread(stored_key, 1, ksize, file) == ksize &&
			fread(stored_value, 1, header.value_size, file) ==
				header.value_size &&
			memcmp(stored_key, key, ksize) == 0 &&
			blob_checksum(stored_key, ksize, stored_value,
				header.value_size) == header.checksum;
	}
	fclose(file);
	free(stored_key);
	if (!valid) {
		free(stored_value);
		/* Treat corrupt or allocation-failed reads as misses without
		 * unlinking: concurrent writers heal corrupt entries atomically via
		 * rename without risking deletion of a freshly published blob. */
		if (owner)
			atomic_fetch_add_explicit(
				&owner->shader_cache_misses, 1, memory_order_relaxed);
		return 0;
	}
	EGLsizeiANDROID result = (EGLsizeiANDROID)header.value_size;
	if (value && value_size >= result)
		memcpy(value, stored_value, header.value_size);
	blob_cache_lock();
	if (kiki_gl_blob_cache.active_users &&
	    strcmp(kiki_gl_blob_cache.dir, dir_copy) == 0) {
		blob_cache_put_mem_locked(
			key, ksize, stored_value, header.value_size, hash);
	}
	blob_cache_unlock();
	if (owner)
		atomic_fetch_add_explicit(
			&owner->shader_cache_hits, 1, memory_order_relaxed);
	free(stored_value);
	return result;
}

static void blob_cache_set(
	const void *key, EGLsizeiANDROID key_size,
	const void *value, EGLsizeiANDROID value_size)
{
	if (!key || !value || key_size <= 0 || value_size <= 0 ||
	    (uint64_t)key_size > KIKI_GL_BLOB_CACHE_MAX_KEY_BYTES ||
	    (uint64_t)value_size > KIKI_GL_BLOB_CACHE_MAX_BLOB_BYTES)
		return;
	uint32_t ksize = (uint32_t)key_size;
	uint32_t vsize = (uint32_t)value_size;
	uint32_t hash = blob_fnv1a_32(UINT32_C(2166136261), key, ksize);

	kiki_gl_renderer_t *owner = kiki_blob_cache_tls_renderer;
	char dir_copy[KIKI_GL_BLOB_CACHE_PATH_CAPACITY];
	uint64_t tmp_id = 0;
	blob_cache_lock();
	if (!kiki_gl_blob_cache.active_users || !kiki_gl_blob_cache.dir[0] ||
	    (owner && !owner->blob_cache_attached)) {
		blob_cache_unlock();
		return;
	}
	blob_cache_put_mem_locked(key, ksize, value, vsize, hash);
	snprintf(dir_copy, sizeof(dir_copy), "%s", kiki_gl_blob_cache.dir);
	tmp_id = ++kiki_gl_blob_cache.tmp_sequence;
	blob_cache_unlock();
	if (owner)
		atomic_fetch_add_explicit(
			&owner->shader_cache_stores, 1, memory_order_relaxed);

	if (blob_ensure_directory(dir_copy) != 0)
		return;

	char hex[KIKI_SHA256_HEX_CAPACITY];
	kiki_sha256_hex(key, ksize, hex);
	char final_path[KIKI_GL_BLOB_CACHE_PATH_CAPACITY + 96u];
	char tmp_path[KIKI_GL_BLOB_CACHE_PATH_CAPACITY + 160u];
	int w1 = snprintf(final_path, sizeof(final_path), "%s/%s.blob",
		dir_copy, hex);
	int w2 = snprintf(tmp_path, sizeof(tmp_path), "%s/%s.tmp.%llu.%llu.%llu",
		dir_copy, hex,
		(unsigned long long)blob_current_pid(),
		(unsigned long long)blob_current_tid(),
		(unsigned long long)tmp_id);
	if (w1 < 0 || (size_t)w1 >= sizeof(final_path) ||
	    w2 < 0 || (size_t)w2 >= sizeof(tmp_path))
		return;

	kiki_path_metadata_t existing_meta;
	int existed = kiki_path_stat(final_path, &existing_meta) == 0;
	int reserved_slot = 0;
	if (!existed) {
		blob_cache_lock();
		if (strcmp(kiki_gl_blob_cache.dir, dir_copy) == 0) {
			if (!kiki_gl_blob_cache.disk_file_count_known) {
				kiki_gl_blob_cache.disk_file_count =
					blob_count_disk_files(dir_copy);
				kiki_gl_blob_cache.disk_file_count_known = 1;
			} else if (kiki_gl_blob_cache.disk_file_count +
			           kiki_gl_blob_cache.disk_in_flight >=
			           KIKI_GL_BLOB_CACHE_MAX_DISK_FILES) {
				kiki_gl_blob_cache.disk_file_count =
					blob_count_disk_files(dir_copy);
			}
			if (kiki_gl_blob_cache.disk_file_count +
			    kiki_gl_blob_cache.disk_in_flight <
			    KIKI_GL_BLOB_CACHE_MAX_DISK_FILES) {
				kiki_gl_blob_cache.disk_in_flight++;
				reserved_slot = 1;
			}
		}
		blob_cache_unlock();
		if (!reserved_slot)
			return;
	}

	FILE *file = blob_open_exclusive_temp(tmp_path);
	if (!file) {
		if (reserved_slot) {
			blob_cache_lock();
			if (strcmp(kiki_gl_blob_cache.dir, dir_copy) == 0 &&
			    kiki_gl_blob_cache.disk_in_flight > 0)
				kiki_gl_blob_cache.disk_in_flight--;
			blob_cache_unlock();
		}
		return;
	}
	kiki_gl_blob_file_header_t header = {
		KIKI_GL_BLOB_FILE_MAGIC,
		KIKI_GL_BLOB_FILE_VERSION,
		ksize,
		vsize,
		blob_checksum(key, ksize, value, vsize),
	};
	int ok = fwrite(&header, sizeof(header), 1, file) == 1 &&
		fwrite(key, 1, ksize, file) == ksize &&
		fwrite(value, 1, vsize, file) == vsize;
	if (fclose(file) != 0)
		ok = 0;
	int renamed = 0;
	blob_cache_lock();
	if (ok)
		renamed = kiki_path_rename_replace(tmp_path, final_path) == 0;
	if (reserved_slot && strcmp(kiki_gl_blob_cache.dir, dir_copy) == 0) {
		if (kiki_gl_blob_cache.disk_in_flight > 0)
			kiki_gl_blob_cache.disk_in_flight--;
		if (renamed)
			kiki_gl_blob_cache.disk_file_count++;
	}
	blob_cache_unlock();
	if (!renamed)
		(void)kiki_path_remove_file(tmp_path);
}

static void blob_cache_attach(
	kiki_gl_renderer_t *renderer, const char *egl_extensions)
{
	kiki_blob_cache_tls_renderer = renderer;
	const char *dir = renderer->shader_cache_dir;
	const char *env_dir = kiki_diagnostic_getenv("KIKI_GL_SHADER_CACHE_DIR");
	if (env_dir) {
		if (!env_dir[0] || strcmp(env_dir, "0") == 0 ||
		    strcmp(env_dir, "off") == 0 || strcmp(env_dir, "none") == 0)
			return;
		dir = env_dir;
	}
	if (!dir || !dir[0] ||
	    strlen(dir) >= sizeof(kiki_gl_blob_cache.dir) ||
	    !renderer->egl.eglSetBlobCacheFuncsANDROID ||
	    !has_extension(egl_extensions, "EGL_ANDROID_blob_cache"))
		return;
	if (blob_ensure_directory(dir) != 0)
		return;

	blob_cache_lock();
	/* Keep one stable cache owner for an active shared EGLDisplay so
	 * overlapping renderers never hijack or drop each other's directory. */
	if (kiki_gl_blob_cache.active_users > 0 &&
	    strcmp(kiki_gl_blob_cache.dir, dir) != 0) {
		blob_cache_unlock();
		return;
	}
	if (kiki_gl_blob_cache.active_users == 0 &&
	    strcmp(kiki_gl_blob_cache.dir, dir) != 0) {
		blob_cache_clear_mem_locked();
		snprintf(kiki_gl_blob_cache.dir, sizeof(kiki_gl_blob_cache.dir),
			"%s", dir);
		kiki_gl_blob_cache.disk_file_count = 0;
		kiki_gl_blob_cache.disk_file_count_known = 0;
	}
	if (kiki_gl_blob_cache.registered_display != renderer->display) {
		if (renderer->egl.eglGetError)
			(void)renderer->egl.eglGetError();
		renderer->egl.eglSetBlobCacheFuncsANDROID(
			renderer->display, blob_cache_set, blob_cache_get);
		EGLint egl_err = renderer->egl.eglGetError
			? renderer->egl.eglGetError() : 0x3000;
		if (egl_err != 0x3000 /* EGL_SUCCESS */) {
			blob_cache_unlock();
			return;
		}
		kiki_gl_blob_cache.registered_display = renderer->display;
	}
	kiki_gl_blob_cache.active_users++;
	renderer->blob_cache_attached = 1;
	blob_cache_unlock();
	GL_DAEMON_LOG("[renderer]", "shader blob cache active dir=%s\n", dir);
}

static void blob_cache_display_add_locked(EGLDisplay display)
{
	if (display == EGL_NO_DISPLAY)
		return;
	int free_slot = -1;
	for (size_t i = 0; i < 8u; ++i) {
		if (kiki_gl_blob_cache.display_refs[i].display == display) {
			kiki_gl_blob_cache.display_refs[i].users++;
			return;
		}
		if (kiki_gl_blob_cache.display_refs[i].users == 0 && free_slot < 0)
			free_slot = (int)i;
	}
	if (free_slot >= 0) {
		kiki_gl_blob_cache.display_refs[free_slot].display = display;
		kiki_gl_blob_cache.display_refs[free_slot].users = 1u;
	}
}

static int blob_cache_display_release_locked(EGLDisplay display)
{
	if (display == EGL_NO_DISPLAY)
		return 0;
	for (size_t i = 0; i < 8u; ++i) {
		if (kiki_gl_blob_cache.display_refs[i].display == display &&
		    kiki_gl_blob_cache.display_refs[i].users > 0) {
			kiki_gl_blob_cache.display_refs[i].users--;
			if (kiki_gl_blob_cache.display_refs[i].users == 0) {
				kiki_gl_blob_cache.display_refs[i].display = EGL_NO_DISPLAY;
				return 1;
			}
			return 0;
		}
	}
	return 1;
}

static void blob_cache_detach_and_terminate(
	kiki_gl_renderer_t *renderer, int terminate_display)
{
	blob_cache_lock();
	if (renderer->blob_cache_attached) {
		renderer->blob_cache_attached = 0;
		if (kiki_gl_blob_cache.active_users > 0)
			kiki_gl_blob_cache.active_users--;
		if (kiki_gl_blob_cache.active_users == 0) {
			blob_cache_clear_mem_locked();
			kiki_gl_blob_cache.dir[0] = '\0';
			kiki_gl_blob_cache.disk_file_count = 0;
			kiki_gl_blob_cache.disk_in_flight = 0;
			kiki_gl_blob_cache.disk_file_count_known = 0;
		}
	}
	if (terminate_display) {
		renderer->display_initialized = 0;
		if (blob_cache_display_release_locked(renderer->display)) {
			(void)renderer->egl.eglTerminate(renderer->display);
			if (kiki_gl_blob_cache.registered_display == renderer->display)
				kiki_gl_blob_cache.registered_display = EGL_NO_DISPLAY;
		}
	}
	blob_cache_unlock();
}

static int initialize_context(kiki_gl_renderer_t *renderer)
{
	if (load_modules(renderer) != 0 || load_egl(renderer) != 0)
		return -1;
#if defined(_WIN32) || defined(__APPLE__)
	renderer->display = renderer->egl.eglGetDisplay(EGL_DEFAULT_DISPLAY);
#else
	if (renderer->egl.eglGetPlatformDisplay)
		renderer->display = renderer->egl.eglGetPlatformDisplay(
			EGL_PLATFORM_SURFACELESS_MESA, NULL, NULL);
	if (renderer->display == EGL_NO_DISPLAY)
		renderer->display = renderer->egl.eglGetDisplay(EGL_DEFAULT_DISPLAY);
#endif
	if (renderer->display == EGL_NO_DISPLAY) {
		renderer_fail(renderer, "EGL could not create a private display");
		return -1;
	}
	EGLint major = 0, minor = 0;
	blob_cache_lock();
	int egl_ok = renderer->egl.eglInitialize(renderer->display, &major, &minor) &&
	             renderer->egl.eglBindAPI(EGL_OPENGL_ES_API);
	if (egl_ok) {
		renderer->display_initialized = 1;
		blob_cache_display_add_locked(renderer->display);
	}
	blob_cache_unlock();
	if (!egl_ok) {
		renderer_fail(renderer, "EGL display initialization failed");
		return -1;
	}
	const char *vendor = renderer->egl.eglQueryString(
		renderer->display, 0x3053u /* EGL_VENDOR */);
	const char *egl_extensions = renderer->egl.eglQueryString(
		renderer->display, EGL_EXTENSIONS);
	GL_DAEMON_LOG(
		"[renderer]", "EGL %d.%d vendor=%s\n",
		major, minor, vendor ? vendor : "?");
	blob_cache_attach(renderer, egl_extensions);
	const EGLint config_attributes[] = {
		EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
		EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
		EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8,
		EGL_NONE,
	};
	EGLint config_count = 0;
	if (!renderer->egl.eglChooseConfig(
	        renderer->display, config_attributes, &renderer->egl_config,
	        1, &config_count) || config_count < 1) {
		renderer_fail(renderer, "EGL could not choose a GLES 3 pbuffer config");
		return -1;
	}
	/* Request ES 3.1 to match the oracle's Mesa context: without the
	 * minor-version attribute EGL treats "3" as 3.0, and ANGLE serves the
	 * lesser context even when its backend can do 3.1. Fall back to the
	 * major-only request where 3.1 is refused. */
	const EGLint context_attributes_31[] = {
		EGL_CONTEXT_CLIENT_VERSION, 3,
		EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE,
	};
	const EGLint context_attributes[] = {
		EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE,
	};
	renderer->context_es31 = 1;
	renderer->context = renderer->egl.eglCreateContext(
		renderer->display, renderer->egl_config, EGL_NO_CONTEXT,
		context_attributes_31);
	if (renderer->context == EGL_NO_CONTEXT) {
		renderer->context_es31 = 0;
		renderer->context = renderer->egl.eglCreateContext(
			renderer->display, renderer->egl_config, EGL_NO_CONTEXT,
			context_attributes);
	}
	if (renderer->context == EGL_NO_CONTEXT) {
		renderer_fail(renderer, "EGL could not create a GLES 3 context");
		return -1;
	}
	const EGLint surface_attributes[] = {
		EGL_WIDTH, (EGLint)renderer->config.width,
		EGL_HEIGHT, (EGLint)renderer->config.height,
		EGL_NONE,
	};
	renderer->surface = renderer->egl.eglCreatePbufferSurface(
		renderer->display, renderer->egl_config, surface_attributes);
	if (renderer->surface == EGL_NO_SURFACE ||
	    !renderer->egl.eglMakeCurrent(
	        renderer->display, renderer->surface, renderer->surface,
	        renderer->context)) {
		renderer_fail(renderer, "EGL could not bind the offscreen surface");
		return -1;
	}
	if (load_gl(renderer) != 0)
		return -1;
	const GLubyte *version = renderer->gl.glGetString(0x1f02u);
	if (!version) {
		renderer_fail(renderer, "the private GLES context has no version string");
		return -1;
	}
	const GLubyte *backend = renderer->gl.glGetString(0x1f01u);
	const char *gl_extensions =
		(const char *)renderer->gl.glGetString(GL_EXTENSIONS);
	const char *native_bc_env = kiki_diagnostic_getenv("KIKI_GL_NATIVE_BC");
	int allow_native_bc = !native_bc_env ||
		(strcmp(native_bc_env, "0") != 0 &&
		 strcmp(native_bc_env, "off") != 0);
	renderer->has_s3tc_dxt1 = allow_native_bc &&
		(has_extension(gl_extensions, "GL_EXT_texture_compression_dxt1") ||
		 has_extension(gl_extensions, "GL_EXT_texture_compression_s3tc"));
	renderer->has_s3tc_dxt5 = allow_native_bc &&
		(has_extension(gl_extensions, "GL_ANGLE_texture_compression_dxt5") ||
		 has_extension(gl_extensions, "GL_EXT_texture_compression_s3tc"));
	GL_DAEMON_LOG(
		"[renderer]",
		"context current: GL_VERSION=%s GL_RENDERER=%s native_bc=%d/%d\n",
		(const char *)version,
		backend ? (const char *)backend : "?",
		renderer->has_s3tc_dxt1, renderer->has_s3tc_dxt5);
	const char *guard_env = kiki_diagnostic_getenv("KIKI_GL_DRAW_GUARD");
	renderer->draw_guard_always = guard_env &&
		(strcmp(guard_env, "1") == 0 || strcmp(guard_env, "always") == 0);
	renderer->draw_guard_log = kiki_diagnostic_getenv("KIKI_GL_DRAW_GUARD_LOG") != NULL;
	GLint max_attribs = 0;
	renderer->gl.glGetIntegerv(0x8869 /*GL_MAX_VERTEX_ATTRIBS*/, &max_attribs);
	if (max_attribs <= 0 || max_attribs > (GLint)KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS)
		max_attribs = 16;
	renderer->max_vertex_attribs = max_attribs;
	free(renderer->vao_shadow);
	renderer->vao_shadow = (kiki_gl_vao_shadow_t *)calloc(
		KIKI_GL_VAO_SHADOW_CAPACITY, sizeof(*renderer->vao_shadow));
	free(renderer->vbo_shadow);
	renderer->vbo_shadow = (kiki_gl_vbo_shadow_t *)calloc(
		KIKI_GL_VBO_SHADOW_CAPACITY, sizeof(*renderer->vbo_shadow));
	renderer->array_buffer = 0;
	memset(renderer->buffer_bindings, 0, sizeof(renderer->buffer_bindings));
	memset(renderer->buffer_binding_uncertain, 0,
		sizeof(renderer->buffer_binding_uncertain));
	renderer->vbo_next_generation = 0;
	renderer->current_vao = 0;
	renderer->current_vao_tracked =
		renderer->vao_shadow != NULL && renderer->vbo_shadow != NULL;
	if (renderer->vao_shadow)
		renderer->vao_shadow[0].valid = 1;
	renderer->gl.glViewport(
		0, 0, (GLsizei)renderer->config.width,
		(GLsizei)renderer->config.height);
#if defined(__linux__)
	(void)initialize_dmabuf_video(renderer);
#endif
#if defined(__APPLE__)
	(void)initialize_iosurface_video(renderer);
#endif
	provide_native_video_device(renderer);
	return 0;
}

#if defined(__linux__) || defined(__APPLE__)
static void retire_pending_video_blit_slot(kiki_gl_renderer_t *renderer,
	kiki_gl_pending_video_blit_t *slot);
static void reap_pending_video_blits(kiki_gl_renderer_t *renderer,
	int drain_all);
#endif

static void close_context(kiki_gl_renderer_t *renderer)
{
	if (renderer->config.video_manager && renderer->native_video_device)
		(void)kiki_video_manager_set_graphics_device(
			renderer->config.video_manager,
			KIKI_VIDEO_GRAPHICS_DEVICE_NONE, NULL);
#if defined(__linux__)
	destroy_dmabuf_video(renderer);
	free(renderer->drm_render_node);
	renderer->drm_render_node = NULL;
#endif
#if defined(__APPLE__)
	destroy_iosurface_video(renderer);
#endif
#if defined(__linux__) || defined(__APPLE__)
	/* Producer video_context is now destroyed; retire any leftover slots whose
	 * fence could not be confirmed before context teardown. */
	for (uint32_t i = 0u; i < KIKI_GL_PENDING_VIDEO_BLIT_CAPACITY; ++i)
		if (renderer->pending_video_blits[i].active)
			retire_pending_video_blit_slot(
				renderer, &renderer->pending_video_blits[i]);
#endif
	(void)drain_capture_pbo(renderer);
	release_capture_pbos(renderer);
	(void)drain_secondary_capture_pbo(renderer);
	release_secondary_capture_pbos(renderer);
	release_display_shared_gl(renderer);
	host_mutex_lock(&renderer->lock);
	void *old_d3d11 = renderer->d3d11_device;
	renderer->d3d11_device = NULL;
	renderer->d3d11_display_share_supported = 0;
	host_mutex_unlock(&renderer->lock);
	if (old_d3d11)
		kiki_display_d3d11_release_device(old_d3d11);
	if (renderer->bc_demote_program && renderer->gl.glDeleteProgram) {
		renderer->gl.glDeleteProgram(renderer->bc_demote_program);
		renderer->bc_demote_program = 0;
	}
	if (renderer->bc_demote_vao && renderer->gl.glDeleteVertexArrays) {
		renderer->gl.glDeleteVertexArrays(1, &renderer->bc_demote_vao);
		renderer->bc_demote_vao = 0;
	}
	if (renderer->scratch_framebuffer &&
	    renderer->gl.glDeleteFramebuffers) {
		renderer->gl.glDeleteFramebuffers(
			1, &renderer->scratch_framebuffer);
		renderer->scratch_framebuffer = 0;
	}
	if (renderer->egl.eglMakeCurrent && renderer->display != EGL_NO_DISPLAY)
		(void)renderer->egl.eglMakeCurrent(
			renderer->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
	if (renderer->egl.eglDestroySurface &&
	    renderer->display != EGL_NO_DISPLAY && renderer->surface != EGL_NO_SURFACE)
		(void)renderer->egl.eglDestroySurface(
			renderer->display, renderer->surface);
	if (renderer->egl.eglDestroyContext &&
	    renderer->display != EGL_NO_DISPLAY && renderer->context != EGL_NO_CONTEXT)
		(void)renderer->egl.eglDestroyContext(
			renderer->display, renderer->context);
	renderer->surface = EGL_NO_SURFACE;
	renderer->context = EGL_NO_CONTEXT;
	renderer->native_video_device = NULL;
	free(renderer->vao_shadow);
	renderer->vao_shadow = NULL;
	free(renderer->vbo_shadow);
	renderer->vbo_shadow = NULL;
	free(renderer->draw_guard_zeros);
	renderer->draw_guard_zeros = NULL;
	renderer->draw_guard_zeros_cap = 0;
	renderer->array_buffer = 0;
	memset(renderer->buffer_bindings, 0, sizeof(renderer->buffer_bindings));
	memset(renderer->buffer_binding_uncertain, 0,
		sizeof(renderer->buffer_binding_uncertain));
	renderer->vbo_next_generation = 0;
	renderer->current_vao = 0;
	renderer->current_vao_tracked = 0;
	renderer->context_es31 = 0;
	renderer->draw_guard_always = 0;
	renderer->draw_guard_log = 0;
	renderer->max_vertex_attribs = 0;
	renderer->has_s3tc_dxt1 = 0;
	renderer->has_s3tc_dxt5 = 0;
	if (kiki_blob_cache_tls_renderer == renderer)
		kiki_blob_cache_tls_renderer = NULL;
	/* Keep the display and modules alive until this thread has exited. Mesa may
	 * unload driver code from eglTerminate while thread-local destructors still
	 * point into that code. */
}

static void close_modules(kiki_gl_renderer_t *renderer)
{
	int terminating = renderer->display_initialized &&
		renderer->egl.eglTerminate &&
		renderer->display != EGL_NO_DISPLAY;
	blob_cache_detach_and_terminate(renderer, terminating);
	renderer->display = EGL_NO_DISPLAY;
	close_module(renderer->libgles);
	close_module(renderer->libegl);
	renderer->libgles = NULL;
	renderer->libegl = NULL;
}

static int set_reply(
	kiki_gl_job_t *job, uint16_t op, const void *payload, size_t payload_bytes)
{
	if (!job || payload_bytes > UINT32_MAX)
		return -1;
	size_t total = sizeof(struct gl_msg_header) + payload_bytes;
	uint8_t *reply = (uint8_t *)malloc(total);
	if (!reply)
		return -1;
	struct gl_msg_header header = {
		op, 0, (uint32_t)payload_bytes,
	};
	memcpy(reply, &header, sizeof(header));
	if (payload_bytes)
		memcpy(reply + sizeof(header), payload, payload_bytes);
	free(job->reply);
	job->reply = reply;
	job->reply_bytes = total;
	return 0;
}

static int reply_ok(kiki_gl_job_t *job)
{
	return set_reply(job, GL_OP_REP_OK, NULL, 0);
}

static int reply_value(kiki_gl_job_t *job, uint32_t value)
{
	struct gl_payload_rep_value payload = { value };
	return set_reply(job, GL_OP_REP_VALUE, &payload, sizeof(payload));
}

static int reply_location(kiki_gl_job_t *job, int32_t location)
{
	struct gl_payload_rep_loc payload = { location };
	return set_reply(job, GL_OP_REP_LOC, &payload, sizeof(payload));
}

static int reply_error(kiki_gl_job_t *job, const char *message)
{
	const char *text = message ? message : "graphics command failed";
	size_t length = strlen(text);
	if (length > UINT32_MAX - sizeof(struct gl_payload_rep_err))
		return -1;
	size_t bytes = sizeof(struct gl_payload_rep_err) + length;
	uint8_t *payload = (uint8_t *)malloc(bytes);
	if (!payload)
		return -1;
	struct gl_payload_rep_err header = { -1, (uint32_t)length };
	memcpy(payload, &header, sizeof(header));
	memcpy(payload + sizeof(header), text, length);
	int result = set_reply(job, GL_OP_REP_ERR, payload, bytes);
	free(payload);
	return result;
}

static int reply_ids(kiki_gl_job_t *job, const GLuint *ids, uint32_t count)
{
	if (count > (UINT32_MAX - sizeof(struct gl_payload_rep_ids)) / sizeof(GLuint))
		return -1;
	size_t bytes = sizeof(struct gl_payload_rep_ids) +
	               (size_t)count * sizeof(GLuint);
	uint8_t *payload = (uint8_t *)malloc(bytes);
	if (!payload)
		return -1;
	struct gl_payload_rep_ids header = { count };
	memcpy(payload, &header, sizeof(header));
	if (count)
		memcpy(payload + sizeof(header), ids, (size_t)count * sizeof(GLuint));
	int result = set_reply(job, GL_OP_REP_IDS, payload, bytes);
	free(payload);
	return result;
}

static int multiply_size(size_t left, size_t right, size_t *result)
{
	if (left && right > SIZE_MAX / left)
		return -1;
	*result = left * right;
	return 0;
}

static uint8_t expand_5_to_8(uint16_t value)
{
	return (uint8_t)((value << 3u) | (value >> 2u));
}

static uint8_t expand_6_to_8(uint16_t value)
{
	return (uint8_t)((value << 2u) | (value >> 4u));
}

static void decode_bc1_block(
	const uint8_t block[8], int transparent,
	uint8_t rgba[4u * 4u * 4u])
{
	uint16_t endpoints[2] = {
		(uint16_t)(block[0] | ((uint16_t)block[1] << 8u)),
		(uint16_t)(block[2] | ((uint16_t)block[3] << 8u)),
	};
	uint8_t color[4][4] = { { 0 } };
	for (unsigned int index = 0; index < 2; index++) {
		color[index][0] = expand_5_to_8((uint16_t)(endpoints[index] >> 11u));
		color[index][1] = expand_6_to_8(
			(uint16_t)((endpoints[index] >> 5u) & 0x3fu));
		color[index][2] = expand_5_to_8(
			(uint16_t)(endpoints[index] & 0x1fu));
		color[index][3] = 255u;
	}
	if (endpoints[0] > endpoints[1]) {
		for (unsigned int channel = 0; channel < 3; channel++) {
			color[2][channel] = (uint8_t)(
				(2u * color[0][channel] + color[1][channel]) / 3u);
			color[3][channel] = (uint8_t)(
				(color[0][channel] + 2u * color[1][channel]) / 3u);
		}
		color[2][3] = 255u;
		color[3][3] = 255u;
	} else {
		for (unsigned int channel = 0; channel < 3; channel++)
			color[2][channel] = (uint8_t)(
				(color[0][channel] + color[1][channel]) / 2u);
		color[2][3] = 255u;
		color[3][3] = transparent ? 0u : 255u;
	}
	uint32_t indices =
		(uint32_t)block[4] |
		((uint32_t)block[5] << 8u) |
		((uint32_t)block[6] << 16u) |
		((uint32_t)block[7] << 24u);
	for (unsigned int pixel = 0; pixel < 16; pixel++) {
		unsigned int index = (indices >> (pixel * 2u)) & 0x3u;
		memcpy(rgba + pixel * 4u, color[index], 4u);
	}
}

static int validate_bc_image_size(
	int32_t width, int32_t height, size_t block_bytes,
	size_t compressed_bytes)
{
	if (width <= 0 || height <= 0)
		return -1;
	size_t block_columns = ((size_t)width + 3u) / 4u;
	size_t block_rows = ((size_t)height + 3u) / 4u;
	size_t block_count = 0;
	size_t expected_bytes = 0;
	if (multiply_size(block_columns, block_rows, &block_count) != 0 ||
	    multiply_size(block_count, block_bytes, &expected_bytes) != 0 ||
	    expected_bytes != compressed_bytes)
		return -1;
	return 0;
}

static int is_s3tc_bc_format(GLenum format)
{
	return format == GL_COMPRESSED_RGB_S3TC_DXT1_EXT ||
	       format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT ||
	       format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
}

static size_t s3tc_bc_block_bytes(GLenum format)
{
	return format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT ? 16u : 8u;
}

static int bc_format_supported(
	const kiki_gl_renderer_t *renderer, GLenum format)
{
	if (format == GL_COMPRESSED_RGB_S3TC_DXT1_EXT ||
	    format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT)
		return renderer->has_s3tc_dxt1;
	if (format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT)
		return renderer->has_s3tc_dxt5;
	return 0;
}

static int decode_bc1_image(
	int32_t width, int32_t height, const uint8_t *compressed,
	size_t compressed_bytes, int transparent, uint8_t **rgba_out)
{
	if (!rgba_out || width <= 0 || height <= 0 || !compressed)
		return -1;
	*rgba_out = NULL;
	size_t block_columns = ((size_t)width + 3u) / 4u;
	size_t block_rows = ((size_t)height + 3u) / 4u;
	size_t block_count = 0;
	size_t expected_bytes = 0;
	size_t pixel_count = 0;
	size_t rgba_bytes = 0;
	if (multiply_size(block_columns, block_rows, &block_count) != 0 ||
	    multiply_size(block_count, 8u, &expected_bytes) != 0 ||
	    expected_bytes != compressed_bytes ||
	    multiply_size((size_t)width, (size_t)height, &pixel_count) != 0 ||
	    multiply_size(pixel_count, 4u, &rgba_bytes) != 0 ||
	    rgba_bytes > KIKI_GL_MAX_SUBMISSION_BYTES)
		return -1;
	uint8_t *rgba = (uint8_t *)malloc(rgba_bytes);
	if (!rgba)
		return -1;
	for (size_t block_y = 0; block_y < block_rows; block_y++)
		for (size_t block_x = 0; block_x < block_columns; block_x++) {
			uint8_t decoded[4u * 4u * 4u];
			const uint8_t *block = compressed +
				(block_y * block_columns + block_x) * 8u;
			decode_bc1_block(block, transparent, decoded);
			for (size_t local_y = 0; local_y < 4u; local_y++) {
				size_t y = block_y * 4u + local_y;
				if (y >= (size_t)height)
					break;
				for (size_t local_x = 0; local_x < 4u; local_x++) {
					size_t x = block_x * 4u + local_x;
					if (x >= (size_t)width)
						break;
					size_t destination = (y * (size_t)width + x) * 4u;
					size_t source = (local_y * 4u + local_x) * 4u;
					memcpy(rgba + destination, decoded + source, 4u);
				}
			}
		}
	*rgba_out = rgba;
	return 0;
}

static void decode_bc3_block(
	const uint8_t block[16], uint8_t rgba[4u * 4u * 4u])
{
	uint8_t alpha[8] = { block[0], block[1], 0, 0, 0, 0, 0, 0 };
	if (alpha[0] > alpha[1]) {
		for (unsigned int index = 1; index <= 6; index++)
			alpha[index + 1u] = (uint8_t)(
				((7u - index) * alpha[0] + index * alpha[1]) / 7u);
	} else {
		for (unsigned int index = 1; index <= 4; index++)
			alpha[index + 1u] = (uint8_t)(
				((5u - index) * alpha[0] + index * alpha[1]) / 5u);
		alpha[6] = 0;
		alpha[7] = 255u;
	}

	uint64_t alpha_indices = 0;
	for (unsigned int index = 0; index < 6; index++)
		alpha_indices |= (uint64_t)block[index + 2u] << (index * 8u);
	uint16_t endpoints[2] = {
		(uint16_t)(block[8] | ((uint16_t)block[9] << 8u)),
		(uint16_t)(block[10] | ((uint16_t)block[11] << 8u)),
	};
	uint8_t color[4][3];
	for (unsigned int index = 0; index < 2; index++) {
		color[index][0] = expand_5_to_8((uint16_t)(endpoints[index] >> 11u));
		color[index][1] = expand_6_to_8(
			(uint16_t)((endpoints[index] >> 5u) & 0x3fu));
		color[index][2] = expand_5_to_8(
			(uint16_t)(endpoints[index] & 0x1fu));
	}
	for (unsigned int channel = 0; channel < 3; channel++) {
		color[2][channel] = (uint8_t)(
			(2u * color[0][channel] + color[1][channel]) / 3u);
		color[3][channel] = (uint8_t)(
			(color[0][channel] + 2u * color[1][channel]) / 3u);
	}
	uint32_t color_indices =
		(uint32_t)block[12] |
		((uint32_t)block[13] << 8u) |
		((uint32_t)block[14] << 16u) |
		((uint32_t)block[15] << 24u);
	for (unsigned int pixel = 0; pixel < 16; pixel++) {
		unsigned int color_index = (color_indices >> (pixel * 2u)) & 0x3u;
		unsigned int alpha_index = (unsigned int)(
			(alpha_indices >> (pixel * 3u)) & 0x7u);
		rgba[pixel * 4u + 0u] = color[color_index][0];
		rgba[pixel * 4u + 1u] = color[color_index][1];
		rgba[pixel * 4u + 2u] = color[color_index][2];
		rgba[pixel * 4u + 3u] = alpha[alpha_index];
	}
}

static int decode_bc3_image(
	int32_t width, int32_t height, const uint8_t *compressed,
	size_t compressed_bytes, uint8_t **rgba_out)
{
	if (!rgba_out || width <= 0 || height <= 0 || !compressed)
		return -1;
	*rgba_out = NULL;
	size_t block_columns = ((size_t)width + 3u) / 4u;
	size_t block_rows = ((size_t)height + 3u) / 4u;
	size_t block_count = 0;
	size_t expected_bytes = 0;
	size_t pixel_count = 0;
	size_t rgba_bytes = 0;
	if (multiply_size(block_columns, block_rows, &block_count) != 0 ||
	    multiply_size(block_count, 16u, &expected_bytes) != 0 ||
	    expected_bytes != compressed_bytes ||
	    multiply_size((size_t)width, (size_t)height, &pixel_count) != 0 ||
	    multiply_size(pixel_count, 4u, &rgba_bytes) != 0 ||
	    rgba_bytes > KIKI_GL_MAX_SUBMISSION_BYTES)
		return -1;
	uint8_t *rgba = (uint8_t *)malloc(rgba_bytes);
	if (!rgba)
		return -1;
	for (size_t block_y = 0; block_y < block_rows; block_y++)
		for (size_t block_x = 0; block_x < block_columns; block_x++) {
			uint8_t decoded[4u * 4u * 4u];
			const uint8_t *block = compressed +
				(block_y * block_columns + block_x) * 16u;
			decode_bc3_block(block, decoded);
			for (size_t local_y = 0; local_y < 4u; local_y++) {
				size_t y = block_y * 4u + local_y;
				if (y >= (size_t)height)
					break;
				for (size_t local_x = 0; local_x < 4u; local_x++) {
					size_t x = block_x * 4u + local_x;
					if (x >= (size_t)width)
						break;
					size_t destination = (y * (size_t)width + x) * 4u;
					size_t source = (local_y * 4u + local_x) * 4u;
					memcpy(rgba + destination, decoded + source, 4u);
				}
			}
		}
	*rgba_out = rgba;
	return 0;
}

static size_t read_pixels_size(
	int width, int height, uint32_t format, uint32_t type)
{
	if (width <= 0 || height <= 0 || type != GL_UNSIGNED_BYTE)
		return 0;
	size_t components = format == GL_RGBA ? 4u : format == GL_RGB ? 3u : 0u;
	size_t pixels = 0, bytes = 0;
	if (!components || multiply_size((size_t)width, (size_t)height, &pixels) != 0 ||
	    multiply_size(pixels, components, &bytes) != 0)
		return 0;
	return bytes;
}

typedef struct {
	GLint alignment;
	GLint row_length;
	GLint skip_rows;
	GLint skip_pixels;
} kiki_gl_pack_state_t;

static void begin_tightly_packed_readback(
	kiki_gl_renderer_t *renderer, kiki_gl_pack_state_t *state)
{
	state->alignment = 4;
	state->row_length = 0;
	state->skip_rows = 0;
	state->skip_pixels = 0;
	renderer->gl.glGetIntegerv(GL_PACK_ALIGNMENT, &state->alignment);
	renderer->gl.glGetIntegerv(GL_PACK_ROW_LENGTH, &state->row_length);
	renderer->gl.glGetIntegerv(GL_PACK_SKIP_ROWS, &state->skip_rows);
	renderer->gl.glGetIntegerv(GL_PACK_SKIP_PIXELS, &state->skip_pixels);
	if (renderer->pixel_pack_buffer)
		renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	if (state->alignment != 1)
		renderer->gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
	if (state->row_length != 0)
		renderer->gl.glPixelStorei(GL_PACK_ROW_LENGTH, 0);
	if (state->skip_rows != 0)
		renderer->gl.glPixelStorei(GL_PACK_SKIP_ROWS, 0);
	if (state->skip_pixels != 0)
		renderer->gl.glPixelStorei(GL_PACK_SKIP_PIXELS, 0);
}

static void end_tightly_packed_readback(
	kiki_gl_renderer_t *renderer, const kiki_gl_pack_state_t *state)
{
	if (state->skip_pixels != 0)
		renderer->gl.glPixelStorei(GL_PACK_SKIP_PIXELS, state->skip_pixels);
	if (state->skip_rows != 0)
		renderer->gl.glPixelStorei(GL_PACK_SKIP_ROWS, state->skip_rows);
	if (state->row_length != 0)
		renderer->gl.glPixelStorei(GL_PACK_ROW_LENGTH, state->row_length);
	if (state->alignment != 1)
		renderer->gl.glPixelStorei(GL_PACK_ALIGNMENT, state->alignment);
	if (renderer->pixel_pack_buffer)
		renderer->gl.glBindBuffer(
			GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
}

static size_t pixel_size(uint32_t format, uint32_t type)
{
	size_t channels = 0;
	switch (format) {
	case 0x1908u: channels = 4u; break; /* RGBA */
	case 0x80e1u: channels = 4u; break; /* BGRA_EXT */
	case 0x1907u: channels = 3u; break; /* RGB */
	case 0x8227u:
	case 0x190au: channels = 2u; break; /* RG / LUMINANCE_ALPHA */
	case 0x1902u:
	case 0x1903u:
	case 0x1906u:
	case 0x1909u:
	case 0x84f9u: channels = 1u; break;
	default: return 0;
	}
	if (type == 0x8363u || type == 0x8033u || type == 0x8034u)
		return 2u;
	if (type == 0x84fau)
		return 4u;
	size_t component_bytes = 0;
	switch (type) {
	case 0x1400u:
	case 0x1401u: component_bytes = 1u; break;
	case 0x1402u:
	case 0x1403u:
	case 0x140bu: component_bytes = 2u; break;
	case 0x1404u:
	case 0x1405u:
	case 0x1406u: component_bytes = 4u; break;
	default: return 0;
	}
	return channels * component_bytes;
}

static int texture_upload_span(
	kiki_gl_renderer_t *renderer, int32_t width, int32_t height,
	uint32_t format, uint32_t type, size_t *span)
{
	if (!span || width <= 0 || height <= 0 || renderer->pixel_unpack_buffer)
		return -1;
	size_t bytes_per_pixel = pixel_size(format, type);
	if (!bytes_per_pixel)
		return -1;
	size_t row_pixels = renderer->unpack_row_length > 0
		? (size_t)renderer->unpack_row_length : (size_t)width;
	size_t alignment = renderer->unpack_alignment > 0
		? (size_t)renderer->unpack_alignment : 1u;
	size_t row_bytes = 0;
	if (multiply_size(row_pixels, bytes_per_pixel, &row_bytes) != 0 ||
	    row_bytes > SIZE_MAX - (alignment - 1u))
		return -1;
	size_t stride = (row_bytes + alignment - 1u) / alignment * alignment;
	size_t rows = (size_t)(height - 1) +
	              (size_t)renderer->unpack_skip_rows;
	size_t prefix = 0;
	if (multiply_size(rows, stride, &prefix) != 0)
		return -1;
	size_t final_pixels = (size_t)renderer->unpack_skip_pixels +
	                      (size_t)width;
	size_t final_bytes = 0;
	if (multiply_size(final_pixels, bytes_per_pixel, &final_bytes) != 0 ||
	    prefix > SIZE_MAX - final_bytes)
		return -1;
	*span = prefix + final_bytes;
	return 0;
}

static int texture_upload_3d_span(
	kiki_gl_renderer_t *renderer, int32_t width, int32_t height,
	int32_t depth, uint32_t format, uint32_t type, size_t *span)
{
	if (!span || width <= 0 || height <= 0 || depth <= 0 ||
	    renderer->pixel_unpack_buffer ||
	    renderer->unpack_row_length < 0 ||
	    renderer->unpack_skip_rows < 0 ||
	    renderer->unpack_skip_pixels < 0 ||
	    renderer->unpack_image_height < 0 ||
	    renderer->unpack_skip_images < 0)
		return -1;
	size_t bytes_per_pixel = pixel_size(format, type);
	if (!bytes_per_pixel)
		return -1;
	size_t row_pixels = renderer->unpack_row_length > 0
		? (size_t)renderer->unpack_row_length : (size_t)width;
	size_t alignment = renderer->unpack_alignment > 0
		? (size_t)renderer->unpack_alignment : 1u;
	size_t row_bytes = 0;
	if (multiply_size(row_pixels, bytes_per_pixel, &row_bytes) != 0 ||
	    row_bytes > SIZE_MAX - (alignment - 1u))
		return -1;
	size_t stride = (row_bytes + alignment - 1u) / alignment * alignment;
	size_t rows_per_image = renderer->unpack_image_height > 0
		? (size_t)renderer->unpack_image_height : (size_t)height;
	size_t image_stride = 0;
	if (multiply_size(rows_per_image, stride, &image_stride) != 0)
		return -1;
	size_t preceding_images =
		(size_t)(depth - 1) + (size_t)renderer->unpack_skip_images;
	size_t prefix = 0;
	if (multiply_size(preceding_images, image_stride, &prefix) != 0)
		return -1;
	size_t preceding_rows =
		(size_t)(height - 1) + (size_t)renderer->unpack_skip_rows;
	size_t row_prefix = 0;
	if (multiply_size(preceding_rows, stride, &row_prefix) != 0 ||
	    prefix > SIZE_MAX - row_prefix)
		return -1;
	prefix += row_prefix;
	size_t final_pixels =
		(size_t)renderer->unpack_skip_pixels + (size_t)width;
	size_t final_bytes = 0;
	if (multiply_size(final_pixels, bytes_per_pixel, &final_bytes) != 0 ||
	    prefix > SIZE_MAX - final_bytes)
		return -1;
	*span = prefix + final_bytes;
	return 0;
}

static int reply_pixels(
	kiki_gl_renderer_t *renderer, kiki_gl_job_t *job,
	const struct gl_payload_read_pixels *request)
{
	GLint read_fbo = 0;
	renderer->gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
	uint32_t max_width = read_fbo ? 4096u : renderer->config.width;
	uint32_t max_height = read_fbo ? 2160u : renderer->config.height;
	size_t bytes = read_pixels_size(
		request->w, request->h, request->format, request->type);
	if (!bytes || request->x < 0 || request->y < 0 ||
	    (uint32_t)request->w > max_width ||
	    (uint32_t)request->h > max_height ||
	    (uint32_t)request->x > max_width - (uint32_t)request->w ||
	    (uint32_t)request->y > max_height - (uint32_t)request->h ||
	    bytes > UINT32_MAX || bytes > KIKI_GL_MAX_SUBMISSION_BYTES)
		return reply_error(job, "unsupported readpixels format");
	size_t payload_bytes = sizeof(struct gl_payload_rep_pixels) + bytes;
	uint8_t *payload = (uint8_t *)malloc(payload_bytes);
	if (!payload)
		return reply_error(job, "readpixels allocation failed");
	struct gl_payload_rep_pixels header = {
		request->w, request->h, request->format, request->type,
		(uint32_t)bytes,
	};
	memcpy(payload, &header, sizeof(header));
	kiki_gl_pack_state_t pack_state;
	begin_tightly_packed_readback(renderer, &pack_state);
	timed_read_pixels(renderer,
		request->x, request->y, request->w, request->h,
		request->format, request->type, payload + sizeof(header));
	end_tightly_packed_readback(renderer, &pack_state);
	int result = set_reply(job, GL_OP_REP_PIXELS, payload, payload_bytes);
	free(payload);
	return result;
}

static void release_capture_pbos(kiki_gl_renderer_t *renderer)
{
	int allocated = 0;
	for (uint32_t index = 0; index < KIKI_GL_CAPTURE_PBO_COUNT; ++index) {
		allocated = allocated || renderer->capture_pbos[index] != 0;
		if (renderer->capture_pbo_fences[index] &&
		    renderer->gl.glDeleteSync)
			renderer->gl.glDeleteSync(
				renderer->capture_pbo_fences[index]);
	}
	if (allocated && renderer->gl.glDeleteBuffers)
		renderer->gl.glDeleteBuffers(
			KIKI_GL_CAPTURE_PBO_COUNT, renderer->capture_pbos);
	memset(renderer->capture_pbos, 0, sizeof(renderer->capture_pbos));
	memset(renderer->capture_pbo_fences, 0,
	       sizeof(renderer->capture_pbo_fences));
	memset(renderer->capture_pbo_presented_us, 0,
	       sizeof(renderer->capture_pbo_presented_us));
	memset(renderer->capture_pbo_sequence, 0,
	       sizeof(renderer->capture_pbo_sequence));
	memset(renderer->capture_pbo_ready, 0,
	       sizeof(renderer->capture_pbo_ready));
	renderer->capture_pbo_next = 0;
	renderer->capture_pbo_count = 0;
	renderer->capture_first_published = 0;
	renderer->capture_pbo_bytes = 0;
}

static int renderer_uses_direct_rgb24(const kiki_gl_renderer_t *renderer)
{
	return renderer->config.acquire_rgb24 != NULL &&
	       renderer->config.finish_rgb24 != NULL;
}

static int renderer_has_primary_capture(const kiki_gl_renderer_t *renderer)
{
	return renderer->config.publish_rgb24 != NULL ||
	       renderer_uses_direct_rgb24(renderer);
}

static int renderer_uses_direct_secondary_rgb24(
	const kiki_gl_renderer_t *renderer)
{
	return renderer->config.acquire_secondary_rgb24 != NULL &&
	       renderer->config.finish_secondary_rgb24 != NULL;
}

static int renderer_has_secondary_capture(const kiki_gl_renderer_t *renderer)
{
	return renderer->config.publish_secondary_rgb24 != NULL ||
	       renderer_uses_direct_secondary_rgb24(renderer);
}

static size_t capture_bytes_per_pixel(const kiki_gl_renderer_t *renderer)
{
	return renderer->config.capture_rgba32_bottom_left ? 4u : 3u;
}

static int prepare_capture_storage(
	kiki_gl_renderer_t *renderer, size_t pixels)
{
	if (pixels > SIZE_MAX / 4u)
		return -1;
	int need_capture_rgb = !renderer_uses_direct_rgb24(renderer);
	size_t bpp = capture_bytes_per_pixel(renderer);
	if (renderer->capture_pixels != pixels) {
		uint8_t *rgba = (uint8_t *)malloc(pixels * 4u);
		uint8_t *rgb = need_capture_rgb
			? (uint8_t *)malloc(pixels * bpp) : NULL;
		if (!rgba || (need_capture_rgb && !rgb)) {
			free(rgba);
			free(rgb);
			return -1;
		}
		free(renderer->capture_rgba);
		free(renderer->capture_rgb);
		renderer->capture_rgba = rgba;
		renderer->capture_rgb = rgb;
		renderer->capture_pixels = pixels;
		release_capture_pbos(renderer);
	}
	if (!renderer->gl.glMapBufferRange || !renderer->gl.glUnmapBuffer ||
	    !renderer->gl.glFenceSync || !renderer->gl.glClientWaitSync ||
	    !renderer->gl.glDeleteSync ||
	    renderer->capture_pbo_bytes == pixels * 4u)
		return 0;
	renderer->gl.glGenBuffers(
		KIKI_GL_CAPTURE_PBO_COUNT, renderer->capture_pbos);
	for (uint32_t index = 0; index < KIKI_GL_CAPTURE_PBO_COUNT; ++index) {
		if (!renderer->capture_pbos[index]) {
			release_capture_pbos(renderer);
			return 0;
		}
		renderer->gl.glBindBuffer(
			GL_PIXEL_PACK_BUFFER, renderer->capture_pbos[index]);
		renderer->gl.glBufferData(
			GL_PIXEL_PACK_BUFFER, (GLsizeiptr)(pixels * 4u), NULL,
			GL_STREAM_READ);
	}
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
	renderer->capture_pbo_bytes = pixels * 4u;
	return 0;
}

static void convert_capture_rgb_to(
	kiki_gl_renderer_t *renderer, const uint8_t *rgba, uint8_t *rgb,
	uint32_t width, uint32_t height, int rotate_180, int inspect,
	uint64_t *nonblack_pixels, uint64_t *pixel_hash)
{
	int source_top_down = renderer->config.present_source_top_down != 0;
	int rgba32_bottom_left = renderer->config.capture_rgba32_bottom_left != 0;
	uint64_t nonblack = 0;
	uint64_t hash = UINT64_C(1469598103934665603);
	if (!inspect) {
		/* Every published frame takes this path; only boot-trace and first
		 * secondary frames are inspected below. */
		if (rgb) {
			if (rgba32_bottom_left) {
				if (rotate_180)
					kiki_rgba_to_rgba32_opaque_rotated_180(
						rgba, rgb, width, height, source_top_down);
				else
					kiki_rgba_to_rgba32_opaque(
						rgba, rgb, width, height, source_top_down);
			} else if (rotate_180) {
				kiki_rgba_to_rgb24_rotated_180(
					rgba, rgb, width, height, !source_top_down);
			} else {
				kiki_rgba_to_rgb24(
					rgba, rgb, width, height, !source_top_down);
			}
		}
		if (nonblack_pixels)
			*nonblack_pixels = nonblack;
		if (pixel_hash)
			*pixel_hash = hash;
		return;
	}
	int flip_y = (rgba32_bottom_left ? source_top_down : !source_top_down) ^
		(rotate_180 != 0);
	size_t dst_bpp = rgba32_bottom_left ? 4u : 3u;
	for (uint32_t y = 0; y < height; y++) {
		const uint8_t *source = rgba +
			(size_t)(flip_y ? (height - y - 1u) : y) * width * 4u;
		uint8_t *destination = rgb ? rgb + (size_t)y * width * dst_bpp : NULL;
		for (uint32_t x = 0; x < width; x++) {
			uint32_t src_x = rotate_180 ? (width - x - 1u) : x;
			uint8_t red = source[src_x * 4u + 0u];
			uint8_t green = source[src_x * 4u + 1u];
			uint8_t blue = source[src_x * 4u + 2u];
			if (destination) {
				destination[x * dst_bpp + 0u] = red;
				destination[x * dst_bpp + 1u] = green;
				destination[x * dst_bpp + 2u] = blue;
				if (rgba32_bottom_left)
					destination[x * dst_bpp + 3u] = 0xffu;
			}
			if (inspect) {
				nonblack += red != 0 || green != 0 || blue != 0;
				hash = (hash ^ red) * UINT64_C(1099511628211);
				hash = (hash ^ green) * UINT64_C(1099511628211);
				hash = (hash ^ blue) * UINT64_C(1099511628211);
			}
		}
	}
	if (nonblack_pixels)
		*nonblack_pixels = nonblack;
	if (pixel_hash)
		*pixel_hash = hash;
}

static void convert_capture_rgb(
	kiki_gl_renderer_t *renderer, const uint8_t *rgba,
	uint32_t width, uint32_t height, int inspect,
	uint64_t *nonblack_pixels, uint64_t *pixel_hash)
{
	convert_capture_rgb_to(
		renderer, rgba, renderer->capture_rgb, width, height,
		renderer->config.present_rotate_180 != 0, inspect,
		nonblack_pixels, pixel_hash);
}

static void release_secondary_capture_pbos(kiki_gl_renderer_t *renderer)
{
	int allocated = 0;
	for (uint32_t index = 0; index < KIKI_GL_CAPTURE_PBO_COUNT; ++index) {
		allocated = allocated ||
			renderer->secondary_capture_pbos[index] != 0;
		if (renderer->secondary_capture_pbo_fences[index] &&
		    renderer->gl.glDeleteSync)
			renderer->gl.glDeleteSync(
				renderer->secondary_capture_pbo_fences[index]);
	}
	if (allocated && renderer->gl.glDeleteBuffers)
		renderer->gl.glDeleteBuffers(
			KIKI_GL_CAPTURE_PBO_COUNT,
			renderer->secondary_capture_pbos);
	memset(renderer->secondary_capture_pbos, 0,
	       sizeof(renderer->secondary_capture_pbos));
	memset(renderer->secondary_capture_pbo_fences, 0,
	       sizeof(renderer->secondary_capture_pbo_fences));
	memset(renderer->secondary_capture_pbo_presented_us, 0,
	       sizeof(renderer->secondary_capture_pbo_presented_us));
	memset(renderer->secondary_capture_pbo_epoch, 0,
	       sizeof(renderer->secondary_capture_pbo_epoch));
	memset(renderer->secondary_capture_pbo_width, 0,
	       sizeof(renderer->secondary_capture_pbo_width));
	memset(renderer->secondary_capture_pbo_height, 0,
	       sizeof(renderer->secondary_capture_pbo_height));
	memset(renderer->secondary_capture_pbo_ready, 0,
	       sizeof(renderer->secondary_capture_pbo_ready));
	renderer->secondary_capture_pbo_next = 0;
	renderer->secondary_capture_pbo_count = 0;
	renderer->secondary_capture_pbo_bytes = 0;
}

static void remove_secondary_capture_pbo(
	kiki_gl_renderer_t *renderer, uint32_t index)
{
	if (renderer->secondary_capture_pbo_fences[index]) {
		renderer->gl.glDeleteSync(
			renderer->secondary_capture_pbo_fences[index]);
		renderer->secondary_capture_pbo_fences[index] = NULL;
	}
	renderer->secondary_capture_pbo_ready[index] = 0;
	renderer->secondary_capture_pbo_presented_us[index] = 0;
	renderer->secondary_capture_pbo_epoch[index] = 0;
	renderer->secondary_capture_pbo_width[index] = 0;
	renderer->secondary_capture_pbo_height[index] = 0;
	if (renderer->secondary_capture_pbo_count)
		--renderer->secondary_capture_pbo_count;
}

static int finish_secondary_capture_pbo(
	kiki_gl_renderer_t *renderer, uint32_t index, GLuint64 wait_ns,
	int fail_on_timeout)
{
	if (!renderer->secondary_capture_pbo_ready[index] ||
	    !renderer->secondary_capture_pbos[index] ||
	    !renderer->secondary_capture_pbo_fences[index])
		return -1;
	uint64_t current_epoch = atomic_load_explicit(
		&renderer->capture_epoch, memory_order_acquire);
	if (renderer->secondary_capture_pbo_epoch[index] != current_epoch) {
		remove_secondary_capture_pbo(renderer, index);
		return 1;
	}
	unsigned forced_timeouts = atomic_load_explicit(
		&renderer->test_capture_poll_timeouts, memory_order_relaxed);
	if (!wait_ns && forced_timeouts && atomic_compare_exchange_strong_explicit(
	        &renderer->test_capture_poll_timeouts, &forced_timeouts,
	        forced_timeouts - 1u, memory_order_relaxed, memory_order_relaxed)) {
		++renderer->work.fence_timeouts;
		return 0;
	}
	uint64_t read_started = renderer->work_profile ? monotonic_microseconds() : 0;
	GLenum wait = renderer->gl.glClientWaitSync(
		renderer->secondary_capture_pbo_fences[index],
		wait_ns ? GL_SYNC_FLUSH_COMMANDS_BIT : 0, wait_ns);
	if (wait == GL_TIMEOUT_EXPIRED) {
		++renderer->work.fence_timeouts;
		if (!fail_on_timeout) {
			if (renderer->work_profile)
				record_timing(&renderer->work.readback,
					monotonic_microseconds() - read_started);
			return 0;
		}
	}
	renderer->gl.glDeleteSync(renderer->secondary_capture_pbo_fences[index]);
	renderer->secondary_capture_pbo_fences[index] = NULL;
	int published = -1;
	uint32_t width = renderer->secondary_capture_pbo_width[index];
	uint32_t height = renderer->secondary_capture_pbo_height[index];
	uint64_t presented_us = renderer->secondary_capture_pbo_presented_us[index];
	uint64_t slot_epoch = renderer->secondary_capture_pbo_epoch[index];
	size_t pixels = (size_t)width * height;
	size_t bpp = capture_bytes_per_pixel(renderer);
	if ((wait == GL_ALREADY_SIGNALED || wait == GL_CONDITION_SATISFIED) &&
	    slot_epoch == atomic_load_explicit(
	        &renderer->capture_epoch, memory_order_acquire)) {
		save_pending_guest_errors(renderer);
		renderer->gl.glBindBuffer(
			GL_PIXEL_PACK_BUFFER,
			renderer->secondary_capture_pbos[index]);
		void *mapped = renderer->gl.glMapBufferRange(
			GL_PIXEL_PACK_BUFFER, 0,
			(GLsizeiptr)(pixels * 4u), GL_MAP_READ_BIT);
		if (mapped) {
			if (renderer_uses_direct_secondary_rgb24(renderer)) {
				void *token = NULL;
				uint8_t *dst = renderer->config.acquire_secondary_rgb24(
					renderer->config.capture_user, width, height,
					pixels * bpp, &token);
				if (dst)
					convert_capture_rgb_to(
						renderer, (const uint8_t *)mapped, dst,
						width, height, 0, 0, NULL, NULL);
				GLboolean unmapped =
					renderer->gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
				int still_current = slot_epoch == atomic_load_explicit(
					&renderer->capture_epoch, memory_order_acquire);
				if (dst)
					renderer->config.finish_secondary_rgb24(
						renderer->config.capture_user, token,
						presented_us,
						(unmapped && still_current) ? 1 : 0);
				published = unmapped ? 1 : -1;
			} else {
				convert_capture_rgb_to(
					renderer, (const uint8_t *)mapped,
					renderer->secondary_rgb, width, height,
					0, 0, NULL, NULL);
				GLboolean unmapped =
					renderer->gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
				if (unmapped) {
					if (slot_epoch == atomic_load_explicit(
					        &renderer->capture_epoch,
					        memory_order_acquire))
						renderer->config.publish_secondary_rgb24(
							renderer->config.capture_user,
							renderer->secondary_rgb, width, height,
							pixels * bpp, presented_us);
					published = 1;
				}
			}
		}
		(void)drain_internal_gl_errors(renderer);
	} else if (slot_epoch != atomic_load_explicit(
	               &renderer->capture_epoch, memory_order_acquire)) {
		published = 1;
	}
	if (renderer->work_profile)
		record_timing(&renderer->work.readback,
			monotonic_microseconds() - read_started);
	remove_secondary_capture_pbo(renderer, index);
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
	return published;
}

static void poll_secondary_capture_pbos(kiki_gl_renderer_t *renderer)
{
	while (renderer->secondary_capture_pbo_count > 0u) {
		uint32_t oldest =
			(renderer->secondary_capture_pbo_next +
			 KIKI_GL_CAPTURE_PBO_COUNT -
			 renderer->secondary_capture_pbo_count) %
			KIKI_GL_CAPTURE_PBO_COUNT;
		int harvested = finish_secondary_capture_pbo(renderer, oldest, 0, 0);
		if (harvested == 0)
			break;
	}
}

static int drain_secondary_capture_pbo(kiki_gl_renderer_t *renderer)
{
	if (!renderer->secondary_capture_pbo_count ||
	    !renderer->secondary_capture_pbo_bytes ||
	    !renderer->secondary_pixels ||
	    !renderer_has_secondary_capture(renderer))
		return 0;
	int result = 0;
	renderer->gl.glFlush();
	while (renderer->secondary_capture_pbo_count) {
		uint32_t pending =
			(renderer->secondary_capture_pbo_next +
			 KIKI_GL_CAPTURE_PBO_COUNT -
			 renderer->secondary_capture_pbo_count) %
			KIKI_GL_CAPTURE_PBO_COUNT;
		if (finish_secondary_capture_pbo(
		        renderer, pending, KIKI_GL_CAPTURE_DRAIN_TIMEOUT_NS, 1) <= 0)
			result = -1;
	}
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
	return result;
}

static int prepare_secondary_capture_storage(
	kiki_gl_renderer_t *renderer, size_t pixels)
{
	if (pixels > SIZE_MAX / 4u)
		return -1;
	int direct = renderer_uses_direct_secondary_rgb24(renderer);
	size_t bpp = capture_bytes_per_pixel(renderer);
	if (renderer->secondary_pixels != pixels) {
		(void)drain_secondary_capture_pbo(renderer);
		uint8_t *rgba = (uint8_t *)malloc(pixels * 4u);
		uint8_t *rgb = !direct ? (uint8_t *)malloc(pixels * bpp) : NULL;
		if (!rgba || (!direct && !rgb)) {
			free(rgba);
			free(rgb);
			return -1;
		}
		free(renderer->secondary_rgba);
		free(renderer->secondary_rgb);
		renderer->secondary_rgba = rgba;
		renderer->secondary_rgb = rgb;
		renderer->secondary_pixels = pixels;
		release_secondary_capture_pbos(renderer);
	}
	if (!renderer->gl.glMapBufferRange || !renderer->gl.glUnmapBuffer ||
	    !renderer->gl.glFenceSync || !renderer->gl.glClientWaitSync ||
	    !renderer->gl.glDeleteSync ||
	    renderer->secondary_capture_pbo_bytes == pixels * 4u)
		return 0;
	save_pending_guest_errors(renderer);
	renderer->gl.glGenBuffers(
		KIKI_GL_CAPTURE_PBO_COUNT, renderer->secondary_capture_pbos);
	int pbo_ok = 1;
	for (uint32_t index = 0; index < KIKI_GL_CAPTURE_PBO_COUNT; ++index) {
		if (!renderer->secondary_capture_pbos[index]) {
			pbo_ok = 0;
			break;
		}
		renderer->gl.glBindBuffer(
			GL_PIXEL_PACK_BUFFER,
			renderer->secondary_capture_pbos[index]);
		renderer->gl.glBufferData(
			GL_PIXEL_PACK_BUFFER, (GLsizeiptr)(pixels * 4u), NULL,
			GL_STREAM_READ);
	}
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
	if (!pbo_ok || drain_internal_gl_errors(renderer) != 0) {
		release_secondary_capture_pbos(renderer);
		return 0;
	}
	renderer->secondary_capture_pbo_bytes = pixels * 4u;
	return 0;
}

/* Secondary display present (e.g. a 480x272 playfield LCD or 848x480
 * projector): prefers zero-copy shared GPU blit when Display 1 sharing is
 * active, skips readback when the host explicitly opted out, and otherwise
 * uses a 3-slot async PBO ring after the initial synchronous frame. */
static int capture_secondary_present(
	kiki_gl_renderer_t *renderer, const struct gl_payload_present *present,
	uint64_t presented_us_override, uint64_t capture_epoch)
{
	if (present->width <= 0 || present->height <= 0 ||
	    (uint32_t)present->width > renderer->config.width ||
	    (uint32_t)present->height > renderer->config.height ||
	    capture_epoch != atomic_load_explicit(
	        &renderer->capture_epoch, memory_order_acquire)) {
		atomic_fetch_add_explicit(
			&renderer->presents, 1, memory_order_release);
		return 0;
	}
	uint64_t presented_us = presented_us_override
		? presented_us_override : monotonic_microseconds();
	if (renderer->shared_displays[1].active &&
	    renderer->shared_displays[1].gl_ready) {
		return capture_present_shared_gpu_display(
			renderer, 1u, present, 0, presented_us);
	}
	atomic_fetch_add_explicit(
		&renderer->presents, 1, memory_order_release);
	if (renderer->config.skip_secondary_capture ||
	    !renderer_has_secondary_capture(renderer))
		return 0;
	uint32_t width = (uint32_t)present->width;
	uint32_t height = (uint32_t)present->height;
	size_t pixels = (size_t)width * height;
	int direct = renderer_uses_direct_secondary_rgb24(renderer);
	size_t bpp = capture_bytes_per_pixel(renderer);
	if (prepare_secondary_capture_storage(renderer, pixels) != 0)
		return -1;
	int pbo_available = renderer->secondary_first_published &&
		renderer->gl.glMapBufferRange && renderer->gl.glUnmapBuffer &&
		renderer->gl.glFenceSync && renderer->gl.glClientWaitSync &&
		renderer->gl.glDeleteSync &&
		renderer->secondary_capture_pbo_bytes == pixels * 4u;
	for (uint32_t index = 0;
	     pbo_available && index < KIKI_GL_CAPTURE_PBO_COUNT; ++index)
		pbo_available = renderer->secondary_capture_pbos[index] != 0;
	GLint previous_read = 0;
	renderer->gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_read);
	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, present->read_fbo);
	kiki_gl_pack_state_t pack_state;
	begin_tightly_packed_readback(renderer, &pack_state);
	if (pbo_available) {
		poll_secondary_capture_pbos(renderer);
		if (renderer->secondary_capture_pbo_count == KIKI_GL_CAPTURE_PBO_COUNT) {
			uint32_t oldest =
				(renderer->secondary_capture_pbo_next +
				 KIKI_GL_CAPTURE_PBO_COUNT -
				 renderer->secondary_capture_pbo_count) %
				KIKI_GL_CAPTURE_PBO_COUNT;
			(void)finish_secondary_capture_pbo(
				renderer, oldest, KIKI_GL_CAPTURE_STALL_WAIT_NS, 0);
		}
		int async_ok = 0;
		if (renderer->secondary_capture_pbo_count < KIKI_GL_CAPTURE_PBO_COUNT) {
			uint32_t next = renderer->secondary_capture_pbo_next;
			save_pending_guest_errors(renderer);
			renderer->gl.glBindBuffer(
				GL_PIXEL_PACK_BUFFER,
				renderer->secondary_capture_pbos[next]);
			timed_read_pixels(renderer,
				0, 0, (GLsizei)width, (GLsizei)height,
				GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			GLenum read_err = drain_internal_gl_errors(renderer);
			GLsync fence = read_err == 0
				? renderer->gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0)
				: NULL;
			GLenum fence_err = drain_internal_gl_errors(renderer);
			if (fence && fence_err == 0) {
				renderer->secondary_capture_pbo_fences[next] = fence;
				renderer->secondary_capture_pbo_presented_us[next] =
					presented_us;
				renderer->secondary_capture_pbo_epoch[next] = capture_epoch;
				renderer->secondary_capture_pbo_width[next] = width;
				renderer->secondary_capture_pbo_height[next] = height;
				renderer->secondary_capture_pbo_ready[next] = 1;
				++renderer->secondary_capture_pbo_count;
				renderer->secondary_capture_pbo_next =
					(next + 1u) % KIKI_GL_CAPTURE_PBO_COUNT;
				renderer->gl.glFlush();
				async_ok = 1;
			} else {
				if (fence)
					renderer->gl.glDeleteSync(fence);
				renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
				(void)drain_secondary_capture_pbo(renderer);
				release_secondary_capture_pbos(renderer);
			}
		} else {
			++renderer->work.capture_skips;
			async_ok = 1;
		}
		if (async_ok) {
			renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
			end_tightly_packed_readback(renderer, &pack_state);
			renderer->gl.glBindFramebuffer(
				GL_READ_FRAMEBUFFER, (GLuint)previous_read);
			return 0;
		}
		/* Async PBO path failed: recover cleanly via synchronous capture. */
		renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	}
	save_pending_guest_errors(renderer);
	renderer->gl.glFlush();
	timed_read_pixels(renderer,
		0, 0, (GLsizei)width, (GLsizei)height,
		GL_RGBA, GL_UNSIGNED_BYTE, renderer->secondary_rgba);
	GLenum sync_err = drain_internal_gl_errors(renderer);
	end_tightly_packed_readback(renderer, &pack_state);
	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous_read);
	if (sync_err != 0 ||
	    capture_epoch != atomic_load_explicit(
	        &renderer->capture_epoch, memory_order_acquire))
		return sync_err != 0 ? -1 : 0;
	int inspect = !renderer->secondary_first_published;
	uint64_t nonblack_pixels = 0;
	uint64_t pixel_hash = 0;
	if (direct) {
		void *token = NULL;
		uint8_t *dst = renderer->config.acquire_secondary_rgb24(
			renderer->config.capture_user, width, height,
			pixels * bpp, &token);
		if (dst || inspect)
			convert_capture_rgb_to(
				renderer, renderer->secondary_rgba, dst,
				width, height, 0, inspect,
				&nonblack_pixels, &pixel_hash);
		if (dst)
			renderer->config.finish_secondary_rgb24(
				renderer->config.capture_user, token, presented_us, 1);
		if (inspect) {
			renderer->secondary_first_published = 1;
			GL_DAEMON_LOG(
				"[secondary-present]",
				"first capture %ux%u fbo=%u nonblack=%llu/%llu\n",
				(unsigned)width, (unsigned)height, present->read_fbo,
				(unsigned long long)nonblack_pixels,
				(unsigned long long)pixels);
		}
		return 0;
	}
	convert_capture_rgb_to(
		renderer, renderer->secondary_rgba, renderer->secondary_rgb,
		width, height, 0, inspect, &nonblack_pixels, &pixel_hash);
	if (inspect) {
		renderer->secondary_first_published = 1;
		GL_DAEMON_LOG(
			"[secondary-present]",
			"first capture %ux%u fbo=%u nonblack=%llu/%llu\n",
			(unsigned)width, (unsigned)height, present->read_fbo,
			(unsigned long long)nonblack_pixels,
			(unsigned long long)pixels);
	}
	renderer->config.publish_secondary_rgb24(
		renderer->config.capture_user, renderer->secondary_rgb,
		width, height, pixels * bpp, presented_us);
	return 0;
}

static int read_capture_pbo(kiki_gl_renderer_t *renderer, uint32_t index,
	GLuint64 wait_ns, int *out_direct_acquired, void **out_direct_token)
{
	if (out_direct_acquired)
		*out_direct_acquired = 0;
	if (out_direct_token)
		*out_direct_token = NULL;
	if (!renderer->capture_pbo_ready[index] ||
	    !renderer->capture_pbos[index] ||
	    !renderer->capture_pbo_fences[index])
		return -1;
	unsigned forced_timeouts = atomic_load_explicit(
		&renderer->test_capture_poll_timeouts, memory_order_relaxed);
	if (!wait_ns && forced_timeouts && atomic_compare_exchange_strong_explicit(
	        &renderer->test_capture_poll_timeouts, &forced_timeouts,
	        forced_timeouts - 1u, memory_order_relaxed, memory_order_relaxed)) {
		++renderer->work.fence_timeouts;
		return 0;
	}
	GLenum wait = renderer->gl.glClientWaitSync(
		renderer->capture_pbo_fences[index],
		wait_ns ? GL_SYNC_FLUSH_COMMANDS_BIT : 0, wait_ns);
	if (wait == GL_TIMEOUT_EXPIRED) {
		++renderer->work.fence_timeouts;
		return 0;
	}
	renderer->gl.glDeleteSync(renderer->capture_pbo_fences[index]);
	renderer->capture_pbo_fences[index] = NULL;
	if (wait != GL_ALREADY_SIGNALED && wait != GL_CONDITION_SATISFIED)
		return -1;
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->capture_pbos[index]);
	void *mapped = atomic_exchange_explicit(
		&renderer->test_fail_next_capture_pbo_map, 0,
		memory_order_relaxed)
		? NULL
		: renderer->gl.glMapBufferRange(
			GL_PIXEL_PACK_BUFFER, 0,
			(GLsizeiptr)renderer->capture_pbo_bytes,
			GL_MAP_READ_BIT);
	if (!mapped)
		return -1;
	if (renderer_uses_direct_rgb24(renderer)) {
		void *token = NULL;
		uint8_t *dst = renderer->config.acquire_rgb24(
			renderer->config.capture_user,
			renderer->capture_pixels * capture_bytes_per_pixel(renderer),
			&token);
		if (dst)
			convert_capture_rgb_to(
				renderer, (const uint8_t *)mapped, dst,
				renderer->config.width, renderer->config.height,
				renderer->config.present_rotate_180 != 0, 0,
				NULL, NULL);
		GLboolean unmapped =
			renderer->gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
		if (atomic_exchange_explicit(
		        &renderer->test_fail_next_capture_pbo_unmap, 0,
		        memory_order_relaxed))
			unmapped = GL_FALSE;
		if (dst) {
			if (out_direct_acquired)
				*out_direct_acquired = 1;
			if (out_direct_token)
				*out_direct_token = token;
			return unmapped ? 1 : -1;
		}
		return unmapped ? 2 : -1;
	}
	convert_capture_rgb(
		renderer, (const uint8_t *)mapped,
		renderer->config.width, renderer->config.height, 0, NULL, NULL);
	GLboolean unmapped = renderer->gl.glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
	if (atomic_exchange_explicit(
	        &renderer->test_fail_next_capture_pbo_unmap, 0,
	        memory_order_relaxed))
		unmapped = GL_FALSE;
	return unmapped ? 1 : -1;
}

static void remove_capture_pbo(kiki_gl_renderer_t *renderer, uint32_t index)
{
	if (renderer->capture_pbo_fences[index]) {
		renderer->gl.glDeleteSync(renderer->capture_pbo_fences[index]);
		renderer->capture_pbo_fences[index] = NULL;
	}
	renderer->capture_pbo_ready[index] = 0;
	renderer->capture_pbo_sequence[index] = 0;
	renderer->capture_pbo_presented_us[index] = 0;
	if (renderer->capture_pbo_count)
		--renderer->capture_pbo_count;
}

static int finish_capture_pbo(
	kiki_gl_renderer_t *renderer, uint32_t index, GLuint64 wait_ns,
	int fail_on_timeout)
{
	uint64_t sequence = renderer->capture_pbo_sequence[index];
	uint64_t presented_us = renderer->capture_pbo_presented_us[index];
	uint64_t slot_epoch = renderer->capture_pbo_epoch[index];
	if (slot_epoch != atomic_load_explicit(
	        &renderer->capture_epoch, memory_order_acquire)) {
		remove_capture_pbo(renderer, index);
		record_submitted_present_result(renderer, sequence, 1);
		return 1;
	}
	int direct_acquired = 0;
	void *direct_token = NULL;
	unsigned forced_timeouts = atomic_load_explicit(
		&renderer->test_capture_poll_timeouts, memory_order_relaxed);
	if (!wait_ns && forced_timeouts && atomic_compare_exchange_strong_explicit(
	        &renderer->test_capture_poll_timeouts, &forced_timeouts,
	        forced_timeouts - 1u, memory_order_relaxed, memory_order_relaxed)) {
		++renderer->work.fence_timeouts;
		return 0;
	}
	uint64_t read_started = renderer->work_profile ? monotonic_microseconds() : 0;
	int published = read_capture_pbo(
		renderer, index, wait_ns, &direct_acquired, &direct_token);
	if (renderer->work_profile)
		record_timing(&renderer->work.readback,
			monotonic_microseconds() - read_started);
	if (published == 0 && !fail_on_timeout)
		return 0;
	if (published == 1) {
		int still_current = slot_epoch == atomic_load_explicit(
			&renderer->capture_epoch, memory_order_acquire);
		if (renderer_uses_direct_rgb24(renderer)) {
			if (direct_acquired)
				renderer->config.finish_rgb24(
					renderer->config.capture_user, direct_token,
					presented_us, still_current ? 1 : 0);
		} else if (still_current) {
			renderer->config.publish_rgb24(
				renderer->config.capture_user, renderer->capture_rgb,
				renderer->capture_pixels * capture_bytes_per_pixel(renderer),
				presented_us);
		}
		if (still_current)
			atomic_fetch_add_explicit(
				&renderer->captured_frames, 1, memory_order_relaxed);
	} else if (published < 0 && direct_acquired) {
		renderer->config.finish_rgb24(
			renderer->config.capture_user, direct_token,
			presented_us, 0);
	}
	remove_capture_pbo(renderer, index);
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
	if (published > 0)
		record_submitted_present_result(renderer, sequence, 1);
	else
		record_submitted_present_terminal_failure(renderer, sequence);
	return published > 0 ? 1 : -1;
}

static int drain_capture_pbo(kiki_gl_renderer_t *renderer)
{
	if (!renderer->capture_pbo_count || !renderer->capture_pbo_bytes ||
	    !renderer->capture_pixels || !renderer_has_primary_capture(renderer))
		return 0;
	int result = 0;
	renderer->gl.glFlush();
	while (renderer->capture_pbo_count) {
		uint32_t pending =
			(renderer->capture_pbo_next + KIKI_GL_CAPTURE_PBO_COUNT -
			 renderer->capture_pbo_count) % KIKI_GL_CAPTURE_PBO_COUNT;
		int published = finish_capture_pbo(
			renderer, pending, KIKI_GL_CAPTURE_DRAIN_TIMEOUT_NS, 1);
		if (published <= 0) {
			result = -1;
			renderer_record_replay_error(
				renderer, "frame capture drain failed");
		}
	}
	renderer->gl.glBindBuffer(
		GL_PIXEL_PACK_BUFFER, renderer->pixel_pack_buffer);
	return result;
}

static void save_pending_guest_errors(kiki_gl_renderer_t *renderer);
static GLenum drain_internal_gl_errors(kiki_gl_renderer_t *renderer);

static void release_display_shared_gl_for_index(
	kiki_gl_renderer_t *renderer, uint32_t display_index)
{
	if (!renderer || display_index >= KIKI_GL_DISPLAY_COUNT)
		return;
	kiki_gl_shared_display_t *sd = &renderer->shared_displays[display_index];
	for (uint32_t i = 0u; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
		if (sd->fences[i] && renderer->gl.glDeleteSync) {
			renderer->gl.glDeleteSync(sd->fences[i]);
			sd->fences[i] = NULL;
		}
		if (sd->fbos[i] && renderer->gl.glDeleteFramebuffers) {
			renderer->gl.glDeleteFramebuffers(1, &sd->fbos[i]);
			sd->fbos[i] = 0;
		}
		if (sd->textures[i] && renderer->gl.glDeleteTextures) {
			renderer->gl.glDeleteTextures(1, &sd->textures[i]);
			sd->textures[i] = 0;
		}
		if (sd->images[i] != EGL_NO_IMAGE_KHR &&
		    renderer->egl.eglDestroyImageKHR &&
		    renderer->display != EGL_NO_DISPLAY) {
			(void)renderer->egl.eglDestroyImageKHR(
				renderer->display, sd->images[i]);
			sd->images[i] = EGL_NO_IMAGE_KHR;
		}
	}
	sd->gl_ready = 0;
	if (sd->active) {
		kiki_display_d3d11_release(sd->active);
		sd->active = NULL;
	}
}

static void release_display_shared_gl(kiki_gl_renderer_t *renderer)
{
	if (!renderer)
		return;
	for (uint32_t d = 0u; d < KIKI_GL_DISPLAY_COUNT; ++d)
		release_display_shared_gl_for_index(renderer, d);
}

static int shared_display_dimensions_valid(
	const kiki_gl_renderer_t *renderer, uint32_t display_index,
	const kiki_display_d3d11_t *desired)
{
	uint32_t w = kiki_display_d3d11_width(desired);
	uint32_t h = kiki_display_d3d11_height(desired);
	if (display_index == 0u)
		return w == renderer->config.width && h == renderer->config.height;
	if (w == 0u || h == 0u ||
	    w > renderer->config.width || h > renderer->config.height)
		return 0;
	if (renderer->config.secondary_width && renderer->config.secondary_height)
		return w == renderer->config.secondary_width &&
		       h == renderer->config.secondary_height;
	return 1;
}

static void apply_display_shared_change_for_index(
	kiki_gl_renderer_t *renderer, uint32_t display_index)
{
	kiki_gl_shared_display_t *sd = &renderer->shared_displays[display_index];
	host_mutex_lock(&renderer->lock);
	uint64_t target_gen = sd->sync_gen;
	if (target_gen == sd->applied_gen) {
		host_mutex_unlock(&renderer->lock);
		return;
	}
	kiki_display_d3d11_t *desired = sd->desired;
	if (desired)
		kiki_display_d3d11_retain(desired);
	host_mutex_unlock(&renderer->lock);

	int ok = 1;
	if (!desired) {
		release_display_shared_gl_for_index(renderer, display_index);
	} else {
#if defined(_WIN32)
		if (!renderer->d3d11_display_share_supported ||
		    !renderer->egl.eglCreateImageKHR ||
		    !renderer->gl.glEGLImageTargetTexture2DOES ||
		    !renderer->gl.glBlitFramebuffer ||
		    !shared_display_dimensions_valid(renderer, display_index, desired)) {
			ok = 0;
		} else {
			EGLImageKHR new_images[KIKI_DISPLAY_D3D11_SLOT_COUNT];
			GLuint new_textures[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {0};
			GLuint new_fbos[KIKI_DISPLAY_D3D11_SLOT_COUNT] = {0};
			for (uint32_t i = 0u; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i)
				new_images[i] = EGL_NO_IMAGE_KHR;

			GLint prev_tex = 0;
			GLint prev_draw_fbo = 0;
			GLfloat prev_clear_color[4] = {0};
			GLboolean prev_color_mask[4] = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
			renderer->gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex);
			renderer->gl.glGetIntegerv(
				GL_DRAW_FRAMEBUFFER_BINDING, &prev_draw_fbo);
			renderer->gl.glGetFloatv(GL_COLOR_CLEAR_VALUE, prev_clear_color);
			renderer->gl.glGetBooleanv(GL_COLOR_WRITEMASK, prev_color_mask);
			GLboolean prev_scissor = renderer->gl.glIsEnabled(GL_SCISSOR_TEST);
			GLboolean prev_discard = renderer->gl.glIsEnabled(GL_RASTERIZER_DISCARD);
			save_pending_guest_errors(renderer);

			for (uint32_t i = 0u; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
				void *angle_tex = kiki_display_d3d11_get_angle_texture(
					desired, i);
				if (!angle_tex) {
					ok = 0;
					break;
				}
				const EGLint attrs[] = { EGL_NONE };
				EGLImageKHR img = renderer->egl.eglCreateImageKHR(
					renderer->display, EGL_NO_CONTEXT,
					EGL_D3D11_TEXTURE_ANGLE, angle_tex,
					attrs);
				if (img == EGL_NO_IMAGE_KHR) {
					ok = 0;
					break;
				}
				new_images[i] = img;
				GLuint tex = 0, fbo = 0;
				renderer->gl.glGenTextures(1, &tex);
				renderer->gl.glBindTexture(GL_TEXTURE_2D, tex);
				renderer->gl.glEGLImageTargetTexture2DOES(GL_TEXTURE_2D, img);
				new_textures[i] = tex;
				renderer->gl.glGenFramebuffers(1, &fbo);
				renderer->gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
				renderer->gl.glFramebufferTexture2D(
					GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
					GL_TEXTURE_2D, tex, 0);
				new_fbos[i] = fbo;
				GLenum fbs = renderer->gl.glCheckFramebufferStatus(
					GL_DRAW_FRAMEBUFFER);
				GLenum gl_err = drain_internal_gl_errors(renderer);
				if (!tex || !fbo || fbs != GL_FRAMEBUFFER_COMPLETE ||
				    gl_err != 0) {
					ok = 0;
					break;
				}
			}

			/* Initialize slot 0 (initial_resource) to opaque black on the GL
			 * worker thread so the host sees deterministic black before the
			 * first guest present without touching ANGLE's immediate context
			 * from a foreign thread. */
			if (ok) {
				if (prev_scissor)
					renderer->gl.glDisable(GL_SCISSOR_TEST);
				if (prev_discard)
					renderer->gl.glDisable(GL_RASTERIZER_DISCARD);
				renderer->gl.glBindFramebuffer(
					GL_DRAW_FRAMEBUFFER, new_fbos[0]);
				renderer->gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
				renderer->gl.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
				renderer->gl.glClear(GL_COLOR_BUFFER_BIT);
				renderer->gl.glColorMask(
					prev_color_mask[0], prev_color_mask[1],
					prev_color_mask[2], prev_color_mask[3]);
				renderer->gl.glClearColor(
					prev_clear_color[0], prev_clear_color[1],
					prev_clear_color[2], prev_clear_color[3]);
				if (prev_discard)
					renderer->gl.glEnable(GL_RASTERIZER_DISCARD);
				if (prev_scissor)
					renderer->gl.glEnable(GL_SCISSOR_TEST);
				if (drain_internal_gl_errors(renderer) != 0) {
					ok = 0;
				} else {
					/* Wait for the one-time black clear to finish on the GPU
					 * before exposing slot 0 (initial_resource) to the host. */
					if (kiki_display_d3d11_has_producer_fence(desired))
						renderer->gl.glFlush();
					else
						renderer->gl.glFinish();
					if (!kiki_display_d3d11_flush_producer_wait(desired))
						ok = 0;
				}
			}

			renderer->gl.glBindFramebuffer(
				GL_DRAW_FRAMEBUFFER, (GLuint)prev_draw_fbo);
			renderer->gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex);

			if (ok) {
				release_display_shared_gl_for_index(renderer, display_index);
				sd->active = desired;
				desired = NULL;
				for (uint32_t i = 0u; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
					sd->images[i] = new_images[i];
					sd->textures[i] = new_textures[i];
					sd->fbos[i] = new_fbos[i];
					sd->fences[i] = NULL;
				}
				sd->gl_ready = 1;
				if (display_index == 0u) {
					(void)drain_capture_pbo(renderer);
					release_capture_pbos(renderer);
				} else {
					(void)drain_secondary_capture_pbo(renderer);
					release_secondary_capture_pbos(renderer);
				}
			} else {
				for (uint32_t i = 0u; i < KIKI_DISPLAY_D3D11_SLOT_COUNT; ++i) {
					if (new_fbos[i] && renderer->gl.glDeleteFramebuffers)
						renderer->gl.glDeleteFramebuffers(1, &new_fbos[i]);
					if (new_textures[i] && renderer->gl.glDeleteTextures)
						renderer->gl.glDeleteTextures(1, &new_textures[i]);
					if (new_images[i] != EGL_NO_IMAGE_KHR &&
					    renderer->egl.eglDestroyImageKHR &&
					    renderer->display != EGL_NO_DISPLAY)
						(void)renderer->egl.eglDestroyImageKHR(
							renderer->display, new_images[i]);
				}
			}
		}
#else
		ok = 0;
#endif
		if (desired)
			kiki_display_d3d11_release(desired);
	}

	host_mutex_lock(&renderer->lock);
	sd->applied_gen = target_gen;
	sd->last_ok = ok;
	if (renderer->client_waiters)
		host_cond_broadcast(&renderer->client_cond);
	host_mutex_unlock(&renderer->lock);
}

static void apply_display_shared_change(kiki_gl_renderer_t *renderer)
{
	uint64_t target_any = atomic_load_explicit(
		&renderer->display_share_sync_gen, memory_order_acquire);
	for (uint32_t d = 0u; d < KIKI_GL_DISPLAY_COUNT; ++d)
		apply_display_shared_change_for_index(renderer, d);
	host_mutex_lock(&renderer->lock);
	renderer->applied_display_share_gen = target_any;
	if (renderer->client_waiters)
		host_cond_broadcast(&renderer->client_cond);
	host_mutex_unlock(&renderer->lock);
}

static int capture_present_shared_gpu_display(
	kiki_gl_renderer_t *renderer, uint32_t display_index,
	const struct gl_payload_present *present,
	uint64_t submitted_sequence, uint64_t presented_us)
{
	kiki_gl_shared_display_t *sd = &renderer->shared_displays[display_index];
	kiki_display_d3d11_t *shared = sd->active;
	uint32_t width = shared ? kiki_display_d3d11_width(shared) : 0u;
	uint32_t height = shared ? kiki_display_d3d11_height(shared) : 0u;
	if (!shared || !sd->gl_ready ||
	    (uint32_t)present->width != width ||
	    (uint32_t)present->height != height) {
		++renderer->work.capture_skips;
		if (display_index == 0u) {
			record_submitted_present_result(renderer, submitted_sequence, 1);
			renderer->window_presents++;
		}
		atomic_fetch_add_explicit(
			&renderer->presents, 1, memory_order_release);
		return 0;
	}
	uint32_t slot = 0u;
	uint64_t write_gen = 0u;
	if (!kiki_display_d3d11_begin_write(shared, &slot, &write_gen)) {
		++renderer->work.capture_skips;
		if (display_index == 0u) {
			record_submitted_present_result(renderer, submitted_sequence, 1);
			renderer->window_presents++;
		}
		atomic_fetch_add_explicit(
			&renderer->presents, 1, memory_order_release);
		return 0;
	}
	const int has_producer_fence =
		kiki_display_d3d11_has_producer_fence(shared);
	if (!has_producer_fence && sd->fences[slot] &&
	    renderer->gl.glClientWaitSync && renderer->gl.glDeleteSync) {
		(void)renderer->gl.glClientWaitSync(
			sd->fences[slot],
			GL_SYNC_FLUSH_COMMANDS_BIT, UINT64_C(50000000));
		renderer->gl.glDeleteSync(sd->fences[slot]);
		sd->fences[slot] = NULL;
	}
	save_pending_guest_errors(renderer);
	GLint prev_read_fbo = 0;
	GLint prev_draw_fbo = 0;
	GLfloat prev_clear_color[4] = {0};
	GLboolean prev_color_mask[4] = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
	renderer->gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_read_fbo);
	renderer->gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prev_draw_fbo);
	renderer->gl.glGetFloatv(GL_COLOR_CLEAR_VALUE, prev_clear_color);
	renderer->gl.glGetBooleanv(GL_COLOR_WRITEMASK, prev_color_mask);
	GLboolean prev_scissor = renderer->gl.glIsEnabled(GL_SCISSOR_TEST);
	GLboolean prev_discard = renderer->gl.glIsEnabled(GL_RASTERIZER_DISCARD);
	if (prev_scissor)
		renderer->gl.glDisable(GL_SCISSOR_TEST);
	if (prev_discard)
		renderer->gl.glDisable(GL_RASTERIZER_DISCARD);

	int rotate_180 = (display_index == 0u &&
	                  renderer->config.present_rotate_180 != 0);
	int bottom_left = (kiki_display_d3d11_flags(shared) & (1u << 2)) != 0u;
	int flip_y = bottom_left
		? ((renderer->config.present_source_top_down != 0) ^ rotate_180)
		: ((renderer->config.present_source_top_down == 0) ^ rotate_180);
	int flip_x = rotate_180;
	GLint dx0 = flip_x ? (GLint)width : 0;
	GLint dx1 = flip_x ? 0 : (GLint)width;
	GLint dy0 = flip_y ? (GLint)height : 0;
	GLint dy1 = flip_y ? 0 : (GLint)height;

	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, present->read_fbo);
	renderer->gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sd->fbos[slot]);
	renderer->gl.glBlitFramebuffer(
		0, 0, (GLint)width, (GLint)height,
		dx0, dy0, dx1, dy1,
		GL_COLOR_BUFFER_BIT, GL_NEAREST);
	/* Match CPU kiki_rgba_to_rgba32_opaque(): force opaque alpha=255. */
	renderer->gl.glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
	renderer->gl.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	renderer->gl.glClear(GL_COLOR_BUFFER_BIT);

	renderer->gl.glColorMask(
		prev_color_mask[0], prev_color_mask[1],
		prev_color_mask[2], prev_color_mask[3]);
	renderer->gl.glClearColor(
		prev_clear_color[0], prev_clear_color[1],
		prev_clear_color[2], prev_clear_color[3]);
	if (prev_discard)
		renderer->gl.glEnable(GL_RASTERIZER_DISCARD);
	if (prev_scissor)
		renderer->gl.glEnable(GL_SCISSOR_TEST);
	renderer->gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prev_draw_fbo);
	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prev_read_fbo);

	GLenum gl_err = drain_internal_gl_errors(renderer);
	if (gl_err != 0) {
		kiki_run_log_fprintf(
			stderr, "gl_daemon.log",
			"[shared-display] display=%u blit error 0x%x (read_fbo=%u %ux%u flip_y=%d)\n",
			(unsigned)display_index, (unsigned)gl_err,
			(unsigned)present->read_fbo,
			(unsigned)width, (unsigned)height, flip_y);
		kiki_display_d3d11_abort_write(shared, slot, 1);
		if (display_index == 0u)
			record_submitted_present_terminal_failure(
				renderer, submitted_sequence);
		return -1;
	}

	if (!has_producer_fence) {
		if (renderer->gl.glFenceSync)
			sd->fences[slot] =
				renderer->gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
		renderer->gl.glFlush();
		kiki_display_d3d11_flush_producer(shared);
	} else {
		/* Flush ANGLE GL commands into the D3D11 immediate context before
		 * commit_write signals the producer ID3D11Fence and flushes. */
		renderer->gl.glFlush();
	}
	uint64_t committed_seq = kiki_display_d3d11_commit_write(
		shared, slot, write_gen, presented_us);
	if (committed_seq != 0u) {
		atomic_fetch_add_explicit(
			&renderer->captured_frames, 1, memory_order_relaxed);
		atomic_fetch_add_explicit(
			&renderer->shared_gpu_presents, 1, memory_order_relaxed);
	} else {
		++renderer->work.capture_skips;
	}
	if (display_index == 0u)
		record_submitted_present_result(renderer, submitted_sequence, 1);
	atomic_fetch_add_explicit(
		&renderer->presents, 1, memory_order_release);
	if (display_index == 0u) {
		renderer->window_presents++;
		renderer_log_present_fps(renderer, present->read_fbo);
	}
	return 0;
}

static int capture_present(
	kiki_gl_renderer_t *renderer, const struct gl_payload_present *present,
	uint64_t submitted_sequence, uint64_t presented_us_override,
	uint64_t capture_epoch)
{
	struct gl_payload_present resolved;
	if (present->flags & GL_PRESENT_FLAG_LATEST_SCENE) {
		resolved = *present;
		resolved.read_fbo = renderer->draw_framebuffer
			? renderer->draw_framebuffer
			: renderer->last_scene_framebuffer;
		resolved.flags &= ~GL_PRESENT_FLAG_LATEST_SCENE;
		present = &resolved;
	}
	if (present->flags & GL_PRESENT_FLAG_PROJECTOR)
		return capture_secondary_present(
			renderer, present, presented_us_override, capture_epoch);
	if (renderer->secondary_capture_pbo_count > 0u)
		poll_secondary_capture_pbos(renderer);
	if (capture_epoch != atomic_load_explicit(
	        &renderer->capture_epoch, memory_order_acquire)) {
		atomic_fetch_add_explicit(
			&renderer->presents, 1, memory_order_release);
		return 0;
	}
	if (present->width != (int32_t)renderer->config.width ||
	    present->height != (int32_t)renderer->config.height ||
	    (present->flags & GL_PRESENT_FLAG_NO_YFLIP) == 0)
		return -1;
	uint64_t main_presents = ++renderer->main_presents;
	int boot_trace_frame = 0;
	uint64_t boot_trace_gap_us = 0;
	int boot_present_trace = atomic_load_explicit(
		&renderer->boot_present_trace, memory_order_relaxed) != 0;
	if (boot_present_trace) {
		uint64_t now_us = monotonic_microseconds();
		if (renderer->boot_trace_last_present_us &&
		    now_us >= renderer->boot_trace_last_present_us)
			boot_trace_gap_us =
				now_us - renderer->boot_trace_last_present_us;
		renderer->boot_trace_last_present_us = now_us;
		int after_gap = boot_trace_gap_us >= UINT64_C(1000000);
		if (after_gap)
			renderer->boot_trace_remaining_frames = 2;
		boot_trace_frame = main_presents <= UINT64_C(8) || after_gap ||
			renderer->boot_trace_remaining_frames > 0;
		if (!after_gap && renderer->boot_trace_remaining_frames > 0)
			renderer->boot_trace_remaining_frames--;
	}
	uint32_t period = renderer->config.capture_every_n_presents;
	if (!period)
		period = 1;
	if ((!renderer_has_primary_capture(renderer) &&
	     !renderer->shared_displays[0].gl_ready) ||
	    (main_presents % period) != 0) {
		renderer->gl.glFlush();
		atomic_fetch_add_explicit(
			&renderer->presents, 1, memory_order_release);
		return 0;
	}
	if (renderer->shared_displays[0].active &&
	    renderer->shared_displays[0].gl_ready &&
	    (!boot_trace_frame || !renderer_has_primary_capture(renderer))) {
		uint64_t presented_us = presented_us_override
			? presented_us_override : monotonic_microseconds();
		return capture_present_shared_gpu_display(
			renderer, 0u, present, submitted_sequence, presented_us);
	}
	renderer->gl.glFlush();
	uint32_t width = renderer->config.width;
	uint32_t height = renderer->config.height;
	size_t pixels = 0;
	if (multiply_size(width, height, &pixels) != 0 || !pixels)
		return -1;
	if (prepare_capture_storage(renderer, pixels) != 0)
		return -1;
	GLint previous_read = 0;
	GLenum framebuffer_status = 0;
	renderer->gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous_read);
	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, present->read_fbo);
	if (boot_trace_frame)
		framebuffer_status =
			renderer->gl.glCheckFramebufferStatus(GL_READ_FRAMEBUFFER);
	kiki_gl_pack_state_t pack_state;
	begin_tightly_packed_readback(renderer, &pack_state);
	uint64_t presented_us = presented_us_override
		? presented_us_override : monotonic_microseconds();
	uint64_t publish_us = 0;
	uint64_t nonblack_pixels = 0;
	uint64_t pixel_hash = UINT64_C(1469598103934665603);
	int publish = 0;
	int capture_failed = 0;
	int capture_deferred = 0;
	int pbo_available = submitted_sequence != 0 &&
		!boot_present_trace &&
		renderer->gl.glMapBufferRange && renderer->gl.glUnmapBuffer &&
		renderer->gl.glFenceSync && renderer->gl.glClientWaitSync &&
		renderer->gl.glDeleteSync &&
		renderer->capture_pbo_bytes == pixels * 4u;
	for (uint32_t index = 0;
	     pbo_available && index < KIKI_GL_CAPTURE_PBO_COUNT; ++index)
		pbo_available = renderer->capture_pbos[index] != 0;
	if (pbo_available && renderer->capture_first_published) {
		uint32_t next = renderer->capture_pbo_next;
		if (renderer->capture_pbo_count >= 2u) {
			uint32_t pending =
				(next + KIKI_GL_CAPTURE_PBO_COUNT -
				 renderer->capture_pbo_count) % KIKI_GL_CAPTURE_PBO_COUNT;
			int harvested = finish_capture_pbo(
				renderer, pending, 0, 0);
			if (harvested < 0) {
				renderer_record_replay_error(
					renderer, "deferred frame capture failed");
			}
		}
		if (renderer->capture_pbo_count == KIKI_GL_CAPTURE_PBO_COUNT) {
			/* Give the oldest readback a bounded chance to finish. A
			 * successful wait frees a slot for this present too; skipping
			 * it would introduce a visible gap despite successful recovery. */
			uint32_t oldest =
				(next + KIKI_GL_CAPTURE_PBO_COUNT -
				 renderer->capture_pbo_count) % KIKI_GL_CAPTURE_PBO_COUNT;
			if (finish_capture_pbo(
			        renderer, oldest, KIKI_GL_CAPTURE_STALL_WAIT_NS, 0) < 0)
				capture_failed = 1;
		}
		if (!capture_failed &&
		    renderer->capture_pbo_count < KIKI_GL_CAPTURE_PBO_COUNT) {
			next = renderer->capture_pbo_next;
			renderer->gl.glBindBuffer(
				GL_PIXEL_PACK_BUFFER, renderer->capture_pbos[next]);
			timed_read_pixels(renderer,
				0, 0, (GLsizei)width, (GLsizei)height,
				GL_RGBA, GL_UNSIGNED_BYTE, NULL);
			GLsync fence = renderer->gl.glFenceSync(
				GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
			if (fence) {
				renderer->capture_pbo_fences[next] = fence;
				renderer->capture_pbo_presented_us[next] = presented_us;
				renderer->capture_pbo_sequence[next] = submitted_sequence;
				renderer->capture_pbo_epoch[next] = capture_epoch;
				renderer->capture_pbo_ready[next] = 1;
				++renderer->capture_pbo_count;
				renderer->capture_pbo_next =
					(next + 1u) % KIKI_GL_CAPTURE_PBO_COUNT;
				capture_deferred = 1;
				/* The flush at present entry precedes this readback and
				 * fence. Submit both now so GPU work can finish while the
				 * game prepares its next frame, even if it goes idle. */
				renderer->gl.glFlush();
			} else {
				capture_failed = 1;
			}
		} else if (!capture_failed) {
			/* Still busy after the bounded wait: keep the previous
			 * published frame without turning GPU pressure into a fault. */
			++renderer->work.capture_skips;
		}
		renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	} else {
		timed_read_pixels(renderer,
			0, 0, (GLsizei)width, (GLsizei)height,
			GL_RGBA, GL_UNSIGNED_BYTE, renderer->capture_rgba);
		if (renderer_uses_direct_rgb24(renderer)) {
			void *token = NULL;
			uint8_t *dst = renderer->config.acquire_rgb24(
				renderer->config.capture_user,
				pixels * capture_bytes_per_pixel(renderer), &token);
			if (dst || boot_trace_frame)
				convert_capture_rgb_to(
					renderer, renderer->capture_rgba, dst,
					width, height,
					renderer->config.present_rotate_180 != 0,
					boot_trace_frame,
					&nonblack_pixels, &pixel_hash);
			if (dst) {
				renderer->capture_first_published = 1;
				renderer->config.finish_rgb24(
					renderer->config.capture_user, token,
					presented_us, 1);
				atomic_fetch_add_explicit(
					&renderer->captured_frames, 1, memory_order_relaxed);
			}
		} else {
			convert_capture_rgb(
				renderer, renderer->capture_rgba,
				width, height, boot_trace_frame,
				&nonblack_pixels, &pixel_hash);
			publish_us = presented_us;
			publish = 1;
		}
	}
	end_tightly_packed_readback(renderer, &pack_state);
	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous_read);
	if (boot_trace_frame)
		GL_DAEMON_LOG(
			"[boot-present]",
			"ordinal=%llu gap_ms=%.3f explicit_fbo=%u "
			"ordered_draw_fbo=%u ordered_last_scene_fbo=%u "
			"status=0x%x nonblack=%llu/%llu hash=%016llx\n",
			(unsigned long long)main_presents,
			(double)boot_trace_gap_us / 1000.0,
			present->read_fbo, renderer->draw_framebuffer,
			renderer->last_scene_framebuffer, framebuffer_status,
			(unsigned long long)nonblack_pixels,
			(unsigned long long)pixels,
			(unsigned long long)pixel_hash);
	if (publish) {
		renderer->capture_first_published = 1;
		renderer->config.publish_rgb24(
			renderer->config.capture_user, renderer->capture_rgb,
			pixels * capture_bytes_per_pixel(renderer), publish_us);
		atomic_fetch_add_explicit(
			&renderer->captured_frames, 1, memory_order_relaxed);
	}
	atomic_fetch_add_explicit(
		&renderer->presents, 1, memory_order_release);
	renderer->window_presents++;
	renderer_log_present_fps(renderer, present->read_fbo);
	return capture_failed ? -1 : capture_deferred ? 1 : 0;
}

static void record_submitted_present_result(
	kiki_gl_renderer_t *renderer, uint64_t sequence, int succeeded)
{
	if (!renderer || !sequence)
		return;
	kiki_gl_present_status_t *status =
		&renderer->present_status[
			sequence % KIKI_GL_PRESENT_STATUS_CAPACITY];
	status->sequence = sequence;
	status->succeeded = succeeded != 0;
	status->terminal_failure = 0;
}

static void record_submitted_present_terminal_failure(
	kiki_gl_renderer_t *renderer, uint64_t sequence)
{
	if (!renderer || !sequence)
		return;
	kiki_gl_present_status_t *status =
		&renderer->present_status[
			sequence % KIKI_GL_PRESENT_STATUS_CAPACITY];
	status->sequence = sequence;
	status->succeeded = 0;
	status->terminal_failure = 1;
}

static int submitted_present_requires_fallback(
	const kiki_gl_renderer_t *renderer, uint64_t sequence)
{
	if (!renderer || !sequence)
		return 0;
	const kiki_gl_present_status_t *status =
		&renderer->present_status[
			sequence % KIKI_GL_PRESENT_STATUS_CAPACITY];
	return status->sequence == sequence && !status->succeeded &&
		!status->terminal_failure;
}

static int submitted_present_pending(
	kiki_gl_renderer_t *renderer, uint64_t sequence)
{
	if (!renderer || !sequence)
		return 0;
	for (uint32_t index = 0; index < KIKI_GL_CAPTURE_PBO_COUNT; index++) {
		if (renderer->capture_pbo_ready[index] &&
		    renderer->capture_pbo_sequence[index] == sequence)
			return 1;
	}
	return 0;
}

static int copy_payload(
	void *destination, size_t destination_bytes,
	const uint8_t *payload, size_t payload_bytes)
{
	if (payload_bytes < destination_bytes)
		return -1;
	memcpy(destination, payload, destination_bytes);
	return 0;
}

static char *payload_string(
	const uint8_t *payload, size_t payload_bytes,
	size_t offset, size_t length)
{
	if (offset > payload_bytes || length > payload_bytes - offset)
		return NULL;
	char *text = (char *)malloc(length + 1u);
	if (!text)
		return NULL;
	memcpy(text, payload + offset, length);
	text[length] = '\0';
	return text;
}

static int patch_external_sampler_source(char **source, size_t *source_bytes)
{
	static const char external_sampler[] = "samplerExternalOES";
	static const char existing_define[] =
		"#define samplerExternalOES sampler2D";
	static const char injection[] =
		"#define samplerExternalOES sampler2D\n";
	static const char extension[] =
		"#extension GL_OES_EGL_image_external";
	char *insert_at;
	char *line_end;
	char *patched;
	size_t prefix_bytes;
	size_t tail_bytes;
	size_t injection_bytes = sizeof(injection) - 1u;
	size_t patched_bytes;

	if (!source || !*source || !source_bytes ||
	    !strstr(*source, external_sampler) ||
	    strstr(*source, existing_define))
		return 0;
	insert_at = strstr(*source, extension);
	if (!insert_at)
		insert_at = strstr(*source, "#version");
	if (insert_at) {
		line_end = strchr(insert_at, '\n');
		insert_at = line_end ? line_end + 1 : *source + *source_bytes;
	} else {
		insert_at = *source;
	}
	prefix_bytes = (size_t)(insert_at - *source);
	tail_bytes = *source_bytes - prefix_bytes;
	if (*source_bytes > SIZE_MAX - injection_bytes - 1u)
		return -1;
	patched_bytes = *source_bytes + injection_bytes;
	patched = (char *)malloc(patched_bytes + 1u);
	if (!patched)
		return -1;
	memcpy(patched, *source, prefix_bytes);
	memcpy(patched + prefix_bytes, injection, injection_bytes);
	memcpy(patched + prefix_bytes + injection_bytes, insert_at, tail_bytes);
	patched[patched_bytes] = '\0';
	free(*source);
	*source = patched;
	*source_bytes = patched_bytes;
	return 0;
}

static kiki_gl_video_texture_t *video_texture_state(
	kiki_gl_renderer_t *renderer, GLuint texture, int create)
{
	kiki_gl_video_texture_t *free_slot = NULL;
	uint32_t old_capacity;
	uint32_t new_capacity;
	kiki_gl_video_texture_t *larger;

	if (!texture)
		return NULL;
	for (uint32_t index = 0; index < renderer->video_texture_capacity; index++) {
		if (renderer->video_textures[index].texture == texture)
			return &renderer->video_textures[index];
		if (!renderer->video_textures[index].texture && !free_slot)
			free_slot = &renderer->video_textures[index];
	}
	if (!create)
		return NULL;
	if (free_slot) {
		free_slot->texture = texture;
		return free_slot;
	}
	old_capacity = renderer->video_texture_capacity;
	new_capacity = old_capacity ? old_capacity * 2u :
		KIKI_GL_VIDEO_TEXTURE_INITIAL_CAPACITY;
	if (new_capacity < old_capacity ||
		(size_t)new_capacity > SIZE_MAX / sizeof(*larger))
		return NULL;
	larger = (kiki_gl_video_texture_t *)realloc(renderer->video_textures,
		(size_t)new_capacity * sizeof(*larger));
	if (!larger)
		return NULL;
	memset(larger + old_capacity, 0,
		(size_t)(new_capacity - old_capacity) * sizeof(*larger));
	renderer->video_textures = larger;
	renderer->video_texture_capacity = new_capacity;
	larger[old_capacity].texture = texture;
	return &larger[old_capacity];
}

#if defined(__linux__) || defined(__APPLE__)
static void retire_pending_video_blit_slot(kiki_gl_renderer_t *renderer,
	kiki_gl_pending_video_blit_t *slot);
static void reap_pending_video_blits(kiki_gl_renderer_t *renderer,
	int drain_all);
#endif

static void release_bound_native_surface(kiki_gl_video_texture_t *state)
{
	if (!state)
		return;
	if (state->bound_native_owner && state->release_bound_native)
		state->release_bound_native(state->bound_native_owner);
	state->bound_native_owner = NULL;
	state->release_bound_native = NULL;
}

static int fbo_attachments_reference_texture(
	const kiki_gl_renderer_t *renderer, GLuint texture)
{
	if (!texture)
		return 0;
	if (renderer->fbo_attachment_tracking_uncertain)
		return 1;
	for (size_t i = 0; i < renderer->fbo_tex_attachment_count; ++i)
		if (renderer->fbo_tex_attachments[i].texture == texture)
			return 1;
	return 0;
}

static void release_deferred_native_textures(
	kiki_gl_renderer_t *renderer, int force_all)
{
	size_t write = 0;
	for (size_t i = 0; i < renderer->deferred_native_texture_count; ++i) {
		kiki_gl_deferred_native_texture_t *entry =
			&renderer->deferred_native_textures[i];
		if (!force_all &&
		    fbo_attachments_reference_texture(renderer, entry->texture)) {
			if (write != i)
				renderer->deferred_native_textures[write] = *entry;
			++write;
			continue;
		}
		if (entry->active_image != EGL_NO_IMAGE_KHR &&
		    renderer->egl.eglDestroyImageKHR &&
		    renderer->display != EGL_NO_DISPLAY) {
			(void)renderer->egl.eglDestroyImageKHR(
				renderer->display, entry->active_image);
		}
		if (entry->bound_native_owner && entry->release_bound_native)
			entry->release_bound_native(entry->bound_native_owner);
	}
	renderer->deferred_native_texture_count = write;
}

static int fbo_has_tracked_attachment(const kiki_gl_renderer_t *renderer,
	GLenum target, GLenum attachment)
{
	GLuint fbo = target == GL_READ_FRAMEBUFFER
		? renderer->read_framebuffer : renderer->draw_framebuffer;
	if (!fbo)
		return 0;
	for (size_t i = 0; i < renderer->fbo_tex_attachment_count; ++i)
		if (renderer->fbo_tex_attachments[i].fbo == fbo &&
		    renderer->fbo_tex_attachments[i].attachment == attachment)
			return 1;
	return 0;
}

static void track_fbo_texture_attachment(kiki_gl_renderer_t *renderer,
	GLenum target, GLenum attachment, GLuint texture)
{
	GLuint fbo = target == GL_READ_FRAMEBUFFER
		? renderer->read_framebuffer : renderer->draw_framebuffer;
	if (!fbo)
		return;
	for (size_t i = 0; i < renderer->fbo_tex_attachment_count; ++i) {
		if (renderer->fbo_tex_attachments[i].fbo == fbo &&
		    renderer->fbo_tex_attachments[i].attachment == attachment) {
			GLuint previous = renderer->fbo_tex_attachments[i].texture;
			if (texture) {
				renderer->fbo_tex_attachments[i].texture = texture;
			} else {
				renderer->fbo_tex_attachments[i] =
					renderer->fbo_tex_attachments[
						--renderer->fbo_tex_attachment_count];
			}
			if (previous && previous != texture &&
			    renderer->deferred_native_texture_count > 0)
				release_deferred_native_textures(renderer, 0);
			return;
		}
	}
	if (!texture)
		return;
	if (renderer->fbo_tex_attachment_count ==
	    renderer->fbo_tex_attachment_capacity) {
		size_t new_cap = renderer->fbo_tex_attachment_capacity
			? renderer->fbo_tex_attachment_capacity * 2u : 16u;
		kiki_gl_fbo_tex_attachment_t *grown =
			(kiki_gl_fbo_tex_attachment_t *)realloc(
				renderer->fbo_tex_attachments,
				new_cap * sizeof(*grown));
		if (!grown) {
			renderer->fbo_attachment_tracking_uncertain = 1;
			return;
		}
		renderer->fbo_tex_attachments = grown;
		renderer->fbo_tex_attachment_capacity = new_cap;
	}
	renderer->fbo_tex_attachments[renderer->fbo_tex_attachment_count++] =
		(kiki_gl_fbo_tex_attachment_t){ fbo, attachment, texture };
}

static void forget_fbo_attachments(kiki_gl_renderer_t *renderer, GLuint fbo)
{
	if (!fbo)
		return;
	size_t write = 0;
	int removed = 0;
	for (size_t i = 0; i < renderer->fbo_tex_attachment_count; ++i) {
		if (renderer->fbo_tex_attachments[i].fbo == fbo) {
			removed = 1;
			continue;
		}
		if (write != i)
			renderer->fbo_tex_attachments[write] =
				renderer->fbo_tex_attachments[i];
		++write;
	}
	renderer->fbo_tex_attachment_count = write;
	if (removed && renderer->deferred_native_texture_count > 0)
		release_deferred_native_textures(renderer, 0);
}

static void detach_deleted_texture_from_bound_fbos(
	kiki_gl_renderer_t *renderer, GLuint texture)
{
	if (!texture)
		return;
	size_t write = 0;
	for (size_t i = 0; i < renderer->fbo_tex_attachment_count; ++i) {
		kiki_gl_fbo_tex_attachment_t *att =
			&renderer->fbo_tex_attachments[i];
		if (att->texture == texture &&
		    (att->fbo == renderer->draw_framebuffer ||
		     att->fbo == renderer->read_framebuffer))
			continue;
		if (write != i)
			renderer->fbo_tex_attachments[write] = *att;
		++write;
	}
	renderer->fbo_tex_attachment_count = write;
}

static void defer_bound_native_texture(kiki_gl_renderer_t *renderer,
	kiki_gl_video_texture_t *state)
{
	if (!state || !state->bound_native_owner)
		return;
	EGLImageKHR active_image = state->bound_egl_image;
	if (active_image != EGL_NO_IMAGE_KHR) {
		if (state->native_image == active_image)
			state->native_image = EGL_NO_IMAGE_KHR;
		for (uint32_t i = 0u; i < KIKI_GL_EGL_IMAGE_CACHE_CAPACITY; ++i) {
			if (state->egl_image_cache[i].image == active_image) {
				memset(&state->egl_image_cache[i], 0,
					sizeof(state->egl_image_cache[i]));
				break;
			}
		}
		state->bound_egl_image = EGL_NO_IMAGE_KHR;
	}
	if (renderer->deferred_native_texture_count ==
	    renderer->deferred_native_texture_capacity) {
		size_t new_cap = renderer->deferred_native_texture_capacity
			? renderer->deferred_native_texture_capacity * 2u : 8u;
		kiki_gl_deferred_native_texture_t *grown =
			(kiki_gl_deferred_native_texture_t *)realloc(
				renderer->deferred_native_textures,
				new_cap * sizeof(*grown));
		if (!grown) {
			/* Fail closed: keep active image/owner leaked until process exit
			 * rather than recycling a texture still attached to an FBO. */
			state->bound_native_owner = NULL;
			state->release_bound_native = NULL;
			return;
		}
		renderer->deferred_native_textures = grown;
		renderer->deferred_native_texture_capacity = new_cap;
	}
	renderer->deferred_native_textures[
		renderer->deferred_native_texture_count++] =
		(kiki_gl_deferred_native_texture_t){
			state->texture,
			state->bound_native_owner,
			state->release_bound_native,
			active_image,
		};
	state->bound_native_owner = NULL;
	state->release_bound_native = NULL;
}

static void release_native_video_image_cache(kiki_gl_renderer_t *renderer,
	kiki_gl_video_texture_t *state)
{
	if (!state)
		return;
	for (uint32_t i = 0u; i < KIKI_GL_EGL_IMAGE_CACHE_CAPACITY; ++i) {
		kiki_gl_egl_image_cache_entry_t *entry = &state->egl_image_cache[i];
		if (entry->image != EGL_NO_IMAGE_KHR &&
			renderer->egl.eglDestroyImageKHR &&
			renderer->display != EGL_NO_DISPLAY) {
			(void)renderer->egl.eglDestroyImageKHR(
				renderer->display, entry->image);
		}
		memset(entry, 0, sizeof(*entry));
	}
	state->egl_image_cache_clock = 0u;
}

static void release_native_video_image(kiki_gl_renderer_t *renderer,
	kiki_gl_video_texture_t *state)
{
	if (!state)
		return;
	if (state->native_image != EGL_NO_IMAGE_KHR &&
		renderer->egl.eglDestroyImageKHR &&
		renderer->display != EGL_NO_DISPLAY) {
		(void)renderer->egl.eglDestroyImageKHR(
			renderer->display, state->native_image);
		state->native_image = EGL_NO_IMAGE_KHR;
	}
	release_native_video_image_cache(renderer, state);
	release_bound_native_surface(state);
	state->bound_egl_image = EGL_NO_IMAGE_KHR;
	state->native_egl_bound = 0;
}

static void release_all_native_video_images(kiki_gl_renderer_t *renderer)
{
#if defined(__linux__) || defined(__APPLE__)
	reap_pending_video_blits(renderer, 1);
#endif
	for (uint32_t index = 0; index < renderer->video_texture_capacity;
		index++)
		release_native_video_image(renderer,
			&renderer->video_textures[index]);
	release_deferred_native_textures(renderer, 1);
	renderer->fbo_tex_attachment_count = 0;
	renderer->fbo_attachment_tracking_uncertain = 0;
#if defined(_WIN32)
	if (renderer->video_fitter) {
		kiki_video_d3d11_fitter_destroy(renderer->video_fitter);
		renderer->video_fitter = NULL;
	}
#endif
}

static GLuint renderer_bound_texture(
	const kiki_gl_renderer_t *renderer, GLenum target)
{
	if (target != GL_TEXTURE_2D)
		return 0;
	if (renderer->active_texture_unit < KIKI_GL_TEXTURE_UNIT_CAPACITY)
		return renderer->bound_textures[renderer->active_texture_unit];
	if (renderer->gl.glGetIntegerv) {
		GLint bound = 0;
		renderer->gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &bound);
		return bound > 0 ? (GLuint)bound : 0;
	}
	return 0;
}

static uint32_t texture_storage_entry_bucket(
	GLenum target, GLint level, GLuint texture)
{
	uint32_t h = (uint32_t)texture * UINT32_C(2654435761);
	h ^= (uint32_t)level * UINT32_C(2246822519);
	h ^= (uint32_t)target * UINT32_C(3266489917);
	h ^= h >> 16u;
	return h & (KIKI_GL_TEXTURE_STORAGE_BUCKETS - 1u);
}

static uint32_t texture_storage_tex_bucket(GLuint texture)
{
	uint32_t h = (uint32_t)texture * UINT32_C(2654435761);
	h ^= h >> 16u;
	return h & (KIKI_GL_TEXTURE_STORAGE_BUCKETS - 1u);
}

static void texture_storage_reset(kiki_gl_renderer_t *renderer)
{
	memset(renderer->texture_storage_entry_buckets, 0xff,
		sizeof(renderer->texture_storage_entry_buckets));
	memset(renderer->texture_storage_tex_buckets, 0xff,
		sizeof(renderer->texture_storage_tex_buckets));
	renderer->texture_storage_allocated = 0;
	renderer->texture_storage_free_head = KIKI_GL_TEXTURE_STORAGE_NONE;
	renderer->texture_storage_live_count = 0;
}

static uint32_t texture_storage_count_for_texture(
	const kiki_gl_renderer_t *renderer, GLuint texture)
{
	uint32_t count = 0;
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	for (uint16_t idx = renderer->texture_storage_tex_buckets[tex_bucket];
	     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
	     idx = renderer->texture_storage[idx].tex_next) {
		if (renderer->texture_storage[idx].texture == texture)
			count++;
	}
	return count;
}

static int texture_storage_has_native_bc(
	const kiki_gl_renderer_t *renderer, GLenum target, GLuint texture,
	int mutable_only)
{
	if (!texture || target != GL_TEXTURE_2D)
		return 0;
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	for (uint16_t idx = renderer->texture_storage_tex_buckets[tex_bucket];
	     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
	     idx = renderer->texture_storage[idx].tex_next) {
		const kiki_gl_texture_storage_t *entry =
			&renderer->texture_storage[idx];
		if (entry->target == target && entry->texture == texture &&
		    entry->compressed_native && (!mutable_only || !entry->immutable))
			return 1;
	}
	return 0;
}

static kiki_gl_texture_storage_t *texture_storage_entry(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level,
	GLuint texture, int create)
{
	uint32_t entry_bucket =
		texture_storage_entry_bucket(target, level, texture);
	for (uint16_t idx = renderer->texture_storage_entry_buckets[entry_bucket];
	     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
	     idx = renderer->texture_storage[idx].entry_next) {
		kiki_gl_texture_storage_t *entry = &renderer->texture_storage[idx];
		if (entry->target == target && entry->level == level &&
		    entry->texture == texture)
			return entry;
	}
	if (!create)
		return NULL;
	uint16_t slot = KIKI_GL_TEXTURE_STORAGE_NONE;
	if (renderer->texture_storage_free_head != KIKI_GL_TEXTURE_STORAGE_NONE) {
		slot = renderer->texture_storage_free_head;
		renderer->texture_storage_free_head =
			renderer->texture_storage[slot].entry_next;
	} else if (renderer->texture_storage_allocated <
	           KIKI_GL_TEXTURE_STORAGE_CAPACITY) {
		slot = renderer->texture_storage_allocated++;
	} else {
		return NULL;
	}
	kiki_gl_texture_storage_t *entry = &renderer->texture_storage[slot];
	memset(entry, 0, sizeof(*entry));
	entry->used = 1;
	entry->target = target;
	entry->level = level;
	entry->texture = texture;
	entry->entry_next = renderer->texture_storage_entry_buckets[entry_bucket];
	renderer->texture_storage_entry_buckets[entry_bucket] = slot;
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	entry->tex_next = renderer->texture_storage_tex_buckets[tex_bucket];
	renderer->texture_storage_tex_buckets[tex_bucket] = slot;
	renderer->texture_storage_live_count++;
	return entry;
}

static void forget_texture_storage(
	kiki_gl_renderer_t *renderer, GLuint texture)
{
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	uint16_t *tex_link = &renderer->texture_storage_tex_buckets[tex_bucket];
	while (*tex_link != KIKI_GL_TEXTURE_STORAGE_NONE) {
		uint16_t slot = *tex_link;
		kiki_gl_texture_storage_t *entry = &renderer->texture_storage[slot];
		if (entry->texture != texture) {
			tex_link = &entry->tex_next;
			continue;
		}
		*tex_link = entry->tex_next;
		uint32_t entry_bucket = texture_storage_entry_bucket(
			entry->target, entry->level, entry->texture);
		uint16_t *entry_link =
			&renderer->texture_storage_entry_buckets[entry_bucket];
		while (*entry_link != KIKI_GL_TEXTURE_STORAGE_NONE) {
			if (*entry_link == slot) {
				*entry_link = entry->entry_next;
				break;
			}
			entry_link = &renderer->texture_storage[*entry_link].entry_next;
		}
		memset(entry, 0, sizeof(*entry));
		entry->entry_next = renderer->texture_storage_free_head;
		entry->tex_next = KIKI_GL_TEXTURE_STORAGE_NONE;
		renderer->texture_storage_free_head = slot;
		if (renderer->texture_storage_live_count > 0)
			renderer->texture_storage_live_count--;
	}
}

static int texture_has_immutable_storage(
	const kiki_gl_renderer_t *renderer, GLenum target, GLuint texture)
{
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	for (uint16_t idx = renderer->texture_storage_tex_buckets[tex_bucket];
	     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
	     idx = renderer->texture_storage[idx].tex_next) {
		const kiki_gl_texture_storage_t *entry =
			&renderer->texture_storage[idx];
		if (entry->target == target && entry->texture == texture &&
		    entry->immutable)
			return 1;
	}
	return 0;
}

static void mark_texture_level_defined(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level)
{
	GLuint texture = renderer_bound_texture(renderer, target);
	kiki_gl_texture_storage_t *storage = texture
		? texture_storage_entry(renderer, target, level, texture, 0)
		: NULL;
	if (storage)
		storage->undefined = 0;
}

static void mark_generated_mip_levels_defined(
	kiki_gl_renderer_t *renderer, GLenum target)
{
	GLuint texture = renderer_bound_texture(renderer, target);
	if (!texture)
		return;
	kiki_gl_texture_storage_t *base =
		texture_storage_entry(renderer, target, 0, texture, 0);
	if (!base || base->undefined)
		return;
	if (!base->compressed_native)
		base->generated_rgba_mips = 1;
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	for (uint16_t idx = renderer->texture_storage_tex_buckets[tex_bucket];
	     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
	     idx = renderer->texture_storage[idx].tex_next) {
		kiki_gl_texture_storage_t *entry =
			&renderer->texture_storage[idx];
		if (entry->target == target && entry->texture == texture)
			entry->undefined = 0;
	}
}

static int can_use_native_bc_image(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level,
	GLuint texture, GLenum internal_format, GLsizei width, GLsizei height,
	GLint border)
{
	/* Native BC requires reliable shadow tracking (2D named texture with a
	 * guaranteed slot in texture_storage) so later sub-updates/demotions stay
	 * consistent. Cube-map faces, default texture 0, units >= 32, and a full
	 * shadow table safely fall back to RGBA. */
	if (target != GL_TEXTURE_2D || !texture || border != 0 || level < 0 ||
	    !bc_format_supported(renderer, internal_format))
		return 0;
	int slot_exists =
		texture_storage_entry(renderer, target, level, texture, 0) != NULL;
	if (!slot_exists &&
	    renderer->texture_storage_live_count >= KIKI_GL_TEXTURE_STORAGE_CAPACITY)
		return 0;
	if (level == 0) {
		if ((width & 3) != 0 || (height & 3) != 0)
			return 0;
		kiki_gl_texture_storage_t *base =
			texture_storage_entry(renderer, target, 0, texture, 0);
		if (base && base->generated_rgba_mips)
			return 0;
		/* Keep mip chain format uniform: if any higher mip level already
		 * exists as RGBA or as a different BC internal format, stay RGBA. */
		uint32_t tex_bucket = texture_storage_tex_bucket(texture);
		for (uint16_t idx = renderer->texture_storage_tex_buckets[tex_bucket];
		     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
		     idx = renderer->texture_storage[idx].tex_next) {
			const kiki_gl_texture_storage_t *entry =
				&renderer->texture_storage[idx];
			if (entry->target == target && entry->texture == texture &&
			    entry->level > 0 &&
			    (!entry->compressed_native ||
			     entry->internal_format != (GLint)internal_format))
				return 0;
		}
		return 1;
	}
	if (level >= 31)
		return 0;
	kiki_gl_texture_storage_t *base =
		texture_storage_entry(renderer, target, 0, texture, 0);
	if (!base || !base->compressed_native ||
	    base->internal_format != (GLint)internal_format)
		return 0;
	GLsizei expected_w = base->width >> level;
	GLsizei expected_h = base->height >> level;
	if (expected_w < 1) expected_w = 1;
	if (expected_h < 1) expected_h = 1;
	return width == expected_w && height == expected_h;
}

/* QEMU's GL daemon treats newly allocated render-target storage as undefined
 * until its first color attachment, then initializes it to opaque black.
 * This prevents a page flip between attachment and the first draw from
 * exposing driver garbage while leaving sampled NULL-backed video textures
 * untouched. Preserve all GL state disturbed by the scratch clear. */
static void clear_undefined_render_target(
	kiki_gl_renderer_t *renderer, GLenum textarget,
	GLuint texture, GLint level)
{
	if (!texture || textarget != GL_TEXTURE_2D)
		return;
	if (!renderer->scratch_framebuffer)
		renderer->gl.glGenFramebuffers(
			1, &renderer->scratch_framebuffer);
	if (!renderer->scratch_framebuffer)
		return;
	GLint previous_draw_framebuffer = 0;
	GLfloat previous_clear_color[4] = {0};
	GLboolean previous_color_mask[4] = {
		GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE,
	};
	renderer->gl.glGetIntegerv(
		GL_DRAW_FRAMEBUFFER_BINDING, &previous_draw_framebuffer);
	renderer->gl.glGetFloatv(
		GL_COLOR_CLEAR_VALUE, previous_clear_color);
	renderer->gl.glGetBooleanv(
		GL_COLOR_WRITEMASK, previous_color_mask);
	GLboolean scissor_enabled =
		renderer->gl.glIsEnabled(GL_SCISSOR_TEST);
	if (scissor_enabled)
		renderer->gl.glDisable(GL_SCISSOR_TEST);
	renderer->gl.glBindFramebuffer(
		GL_DRAW_FRAMEBUFFER, renderer->scratch_framebuffer);
	renderer->gl.glFramebufferTexture2D(
		GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
		textarget, texture, level);
	renderer->gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	renderer->gl.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	renderer->gl.glClear(GL_COLOR_BUFFER_BIT);
	renderer->gl.glColorMask(
		previous_color_mask[0], previous_color_mask[1],
		previous_color_mask[2], previous_color_mask[3]);
	renderer->gl.glClearColor(
		previous_clear_color[0], previous_clear_color[1],
		previous_clear_color[2], previous_clear_color[3]);
	if (scissor_enabled)
		renderer->gl.glEnable(GL_SCISSOR_TEST);
	renderer->gl.glBindFramebuffer(
		GL_DRAW_FRAMEBUFFER, (GLuint)previous_draw_framebuffer);
}

static void forget_video_texture(kiki_gl_renderer_t *renderer, GLuint texture)
{
	forget_texture_storage(renderer, texture);
	detach_deleted_texture_from_bound_fbos(renderer, texture);
	for (uint32_t index = 0; index < renderer->video_texture_capacity; index++)
		if (renderer->video_textures[index].texture == texture) {
#if defined(__linux__) || defined(__APPLE__)
			if (renderer->pending_video_blit_count > 0u)
				reap_pending_video_blits(renderer, 1);
#endif
			if (renderer->video_textures[index].bound_native_owner &&
			    fbo_attachments_reference_texture(renderer, texture)) {
				defer_bound_native_texture(
					renderer, &renderer->video_textures[index]);
			}
			release_native_video_image(
				renderer, &renderer->video_textures[index]);
			renderer->video_textures[index] = (kiki_gl_video_texture_t){0};
		}
	for (uint32_t index = 0; index < KIKI_GL_TEXTURE_UNIT_CAPACITY; index++)
		if (renderer->bound_textures[index] == texture)
			renderer->bound_textures[index] = 0;
}

static void mark_bound_video_texture_dirty(
	kiki_gl_renderer_t *renderer, GLenum target, int storage_replaced)
{
	if (target != GL_TEXTURE_2D ||
	    renderer->active_texture_unit >= KIKI_GL_TEXTURE_UNIT_CAPACITY)
		return;
	kiki_gl_video_texture_t *state = video_texture_state(
		renderer, renderer->bound_textures[renderer->active_texture_unit], 0);
	if (state) {
		state->decoded = 0;
		if (storage_replaced) {
			release_native_video_image(renderer, state);
			state->native_copy = 0;
			state->storage_width = 0;
			state->storage_height = 0;
			state->storage_internal_format = 0;
		}
	}
}

static int bound_video_texture_has_native_pin(
	kiki_gl_renderer_t *renderer, GLenum target)
{
	if (target != GL_TEXTURE_2D ||
	    renderer->active_texture_unit >= KIKI_GL_TEXTURE_UNIT_CAPACITY)
		return 0;
	kiki_gl_video_texture_t *state = video_texture_state(
		renderer, renderer->bound_textures[renderer->active_texture_unit], 0);
	return state && (state->bound_native_owner != NULL || state->native_egl_bound);
}

static GLuint begin_rgba_upload(
	kiki_gl_renderer_t *renderer, GLint row_length_pixels)
{
	GLuint unpack_buffer = renderer->pixel_unpack_buffer;
	if (unpack_buffer)
		renderer->gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
	/* Callers upload RGBA8 (4 bytes/pixel) with a 4-byte-aligned row stride,
	 * so unpack_alignment <= 4 needs no change. */
	if (renderer->unpack_alignment > 4)
		renderer->gl.glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	if (renderer->unpack_row_length != row_length_pixels)
		renderer->gl.glPixelStorei(GL_UNPACK_ROW_LENGTH, row_length_pixels);
	if (renderer->unpack_skip_rows != 0)
		renderer->gl.glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
	if (renderer->unpack_skip_pixels != 0)
		renderer->gl.glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
	if (renderer->unpack_image_height != 0)
		renderer->gl.glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, 0);
	if (renderer->unpack_skip_images != 0)
		renderer->gl.glPixelStorei(GL_UNPACK_SKIP_IMAGES, 0);
	return unpack_buffer;
}

static void end_rgba_upload(
	kiki_gl_renderer_t *renderer, GLuint unpack_buffer, GLint row_length_pixels)
{
	if (renderer->unpack_alignment > 4)
		renderer->gl.glPixelStorei(
			GL_UNPACK_ALIGNMENT, renderer->unpack_alignment);
	if (renderer->unpack_row_length != row_length_pixels)
		renderer->gl.glPixelStorei(
			GL_UNPACK_ROW_LENGTH, renderer->unpack_row_length);
	if (renderer->unpack_skip_rows != 0)
		renderer->gl.glPixelStorei(
			GL_UNPACK_SKIP_ROWS, renderer->unpack_skip_rows);
	if (renderer->unpack_skip_pixels != 0)
		renderer->gl.glPixelStorei(
			GL_UNPACK_SKIP_PIXELS, renderer->unpack_skip_pixels);
	if (renderer->unpack_image_height != 0)
		renderer->gl.glPixelStorei(
			GL_UNPACK_IMAGE_HEIGHT, renderer->unpack_image_height);
	if (renderer->unpack_skip_images != 0)
		renderer->gl.glPixelStorei(
			GL_UNPACK_SKIP_IMAGES, renderer->unpack_skip_images);
	if (unpack_buffer)
		renderer->gl.glBindBuffer(GL_PIXEL_UNPACK_BUFFER, unpack_buffer);
}

static GLuint begin_tightly_packed_upload(kiki_gl_renderer_t *renderer)
{
	return begin_rgba_upload(renderer, 0);
}

static void end_tightly_packed_upload(
	kiki_gl_renderer_t *renderer, GLuint unpack_buffer)
{
	end_rgba_upload(renderer, unpack_buffer, 0);
}

static void upload_strided_rgba_level(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level,
	GLint internal_format, GLsizei width, GLsizei height, GLint border,
	GLint row_length_pixels, const uint8_t *rgba)
{
	GLuint unpack_buffer = begin_rgba_upload(renderer, row_length_pixels);
	renderer->gl.glTexImage2D(
		target, level, internal_format, width, height, border,
		GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	end_rgba_upload(renderer, unpack_buffer, row_length_pixels);
}

static void upload_tight_rgba_level(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level,
	GLint internal_format, GLsizei width, GLsizei height, GLint border,
	const uint8_t *rgba)
{
	upload_strided_rgba_level(
		renderer, target, level, internal_format, width, height, border, 0,
		rgba);
}

static void upload_tight_rgba(
	kiki_gl_renderer_t *renderer, GLenum target, GLint internal_format,
	GLsizei width, GLsizei height, const uint8_t *rgba)
{
	upload_tight_rgba_level(
		renderer, target, 0, internal_format, width, height, 0, rgba);
}

static void update_strided_rgba(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level,
	GLint xoffset, GLint yoffset, GLsizei width, GLsizei height,
	GLint row_length_pixels, const uint8_t *rgba)
{
	GLuint unpack_buffer = begin_rgba_upload(renderer, row_length_pixels);
	renderer->gl.glTexSubImage2D(
		target, level, xoffset, yoffset, width, height,
		GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	end_rgba_upload(renderer, unpack_buffer, row_length_pixels);
}

static void update_tight_rgba(
	kiki_gl_renderer_t *renderer, GLenum target, GLint level,
	GLint xoffset, GLint yoffset, GLsizei width, GLsizei height,
	const uint8_t *rgba)
{
	update_strided_rgba(
		renderer, target, level, xoffset, yoffset, width, height, 0, rgba);
}

typedef struct scale_rgba_x_tap {
	size_t src_byte_offset;
	size_t next_byte_offset;
	uint32_t weight;
	uint32_t inv_weight;
} scale_rgba_x_tap_t;

static uint8_t *ensure_video_scale_scratch(
	kiki_gl_renderer_t *renderer, size_t needed_bytes)
{
	if (needed_bytes <= renderer->video_scale_scratch_capacity)
		return renderer->video_scale_scratch;
	uint8_t *grown = (uint8_t *)realloc(
		renderer->video_scale_scratch, needed_bytes);
	if (!grown)
		return NULL;
	renderer->video_scale_scratch = grown;
	renderer->video_scale_scratch_capacity = needed_bytes;
	return grown;
}

static uint32_t *ensure_video_scale_row_cache(
	kiki_gl_renderer_t *renderer, size_t needed_u32s)
{
	if (needed_u32s <= renderer->video_scale_row_cache_capacity)
		return renderer->video_scale_row_cache;
	size_t bytes = 0;
	if (multiply_size(needed_u32s, sizeof(uint32_t), &bytes) != 0)
		return NULL;
	uint32_t *grown = (uint32_t *)realloc(
		renderer->video_scale_row_cache, bytes);
	if (!grown)
		return NULL;
	renderer->video_scale_row_cache = grown;
	renderer->video_scale_row_cache_capacity = needed_u32s;
	return grown;
}

static void scale_rgba_row_horizontal(const uint8_t *src_row,
	const scale_rgba_x_tap_t *taps, uint32_t target_width, uint32_t *dst_row)
{
#if defined(KIKI_GL_SCALE_SSE2)
	const __m128i zero = _mm_setzero_si128();
	for (uint32_t x = 0; x < target_width; ++x) {
		uint32_t v0, v1;
		memcpy(&v0, src_row + taps[x].src_byte_offset, 4u);
		memcpy(&v1, src_row + taps[x].next_byte_offset, 4u);
		__m128i p0 = _mm_unpacklo_epi16(
			_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v0), zero), zero);
		__m128i p1 = _mm_unpacklo_epi16(
			_mm_unpacklo_epi8(_mm_cvtsi32_si128((int)v1), zero), zero);
		__m128i w_v = _mm_set1_epi32((int)taps[x].weight);
		__m128i iw_v = _mm_set1_epi32((int)taps[x].inv_weight);
		__m128i rb = _mm_add_epi64(
			_mm_mul_epu32(p0, iw_v), _mm_mul_epu32(p1, w_v));
		__m128i ga = _mm_add_epi64(
			_mm_mul_epu32(_mm_srli_epi64(p0, 32), iw_v),
			_mm_mul_epu32(_mm_srli_epi64(p1, 32), w_v));
		_mm_storeu_si128((__m128i *)(dst_row + (size_t)x * 4u),
			_mm_or_si128(rb, _mm_slli_epi64(ga, 32)));
	}
#elif defined(KIKI_GL_SCALE_NEON)
	for (uint32_t x = 0; x < target_width; ++x) {
		uint32_t v0, v1;
		memcpy(&v0, src_row + taps[x].src_byte_offset, 4u);
		memcpy(&v1, src_row + taps[x].next_byte_offset, 4u);
		uint32x4_t p0 = vmovl_u16(vget_low_u16(
			vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(v0)))));
		uint32x4_t p1 = vmovl_u16(vget_low_u16(
			vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(v1)))));
		uint32x4_t res = vmlaq_n_u32(
			vmulq_n_u32(p0, taps[x].inv_weight), p1, taps[x].weight);
		vst1q_u32(dst_row + (size_t)x * 4u, res);
	}
#else
	for (uint32_t x = 0; x < target_width; ++x) {
		const uint8_t *p0 = src_row + taps[x].src_byte_offset;
		const uint8_t *p1 = src_row + taps[x].next_byte_offset;
		uint32_t w = taps[x].weight;
		uint32_t iw = taps[x].inv_weight;
		uint32_t *out = dst_row + (size_t)x * 4u;
		out[0] = (uint32_t)p0[0] * iw + (uint32_t)p1[0] * w;
		out[1] = (uint32_t)p0[1] * iw + (uint32_t)p1[1] * w;
		out[2] = (uint32_t)p0[2] * iw + (uint32_t)p1[2] * w;
		out[3] = (uint32_t)p0[3] * iw + (uint32_t)p1[3] * w;
	}
#endif
}

static void blend_rgba_rows_vertical_zero(
	const uint32_t *row0, size_t channel_count, uint8_t *dst_row)
{
#if defined(KIKI_GL_SCALE_SSE2)
	const __m128i zero = _mm_setzero_si128();
	const __m128i round16 = _mm_set1_epi32(32768);
	size_t i = 0;
	for (; i + 8u <= channel_count; i += 8u) {
		__m128i a = _mm_srli_epi32(
			_mm_add_epi32(_mm_loadu_si128((const __m128i *)(row0 + i)), round16), 16);
		__m128i b = _mm_srli_epi32(
			_mm_add_epi32(_mm_loadu_si128((const __m128i *)(row0 + i + 4u)), round16), 16);
		__m128i p8 = _mm_packus_epi16(_mm_packs_epi32(a, b), zero);
		_mm_storel_epi64((__m128i *)(dst_row + i), p8);
	}
	for (; i < channel_count; ++i)
		dst_row[i] = (uint8_t)((row0[i] + UINT32_C(32768)) >> 16);
#elif defined(KIKI_GL_SCALE_NEON)
	const uint32x4_t round16 = vdupq_n_u32(32768u);
	size_t i = 0;
	for (; i + 8u <= channel_count; i += 8u) {
		uint16x4_t a = vshrn_n_u32(vaddq_u32(vld1q_u32(row0 + i), round16), 16);
		uint16x4_t b = vshrn_n_u32(vaddq_u32(vld1q_u32(row0 + i + 4u), round16), 16);
		vst1_u8(dst_row + i, vmovn_u16(vcombine_u16(a, b)));
	}
	for (; i < channel_count; ++i)
		dst_row[i] = (uint8_t)((row0[i] + UINT32_C(32768)) >> 16);
#else
	for (size_t i = 0; i < channel_count; ++i)
		dst_row[i] = (uint8_t)((row0[i] + UINT32_C(32768)) >> 16);
#endif
}

static void blend_rgba_rows_vertical(
	const uint32_t *row0, const uint32_t *row1, size_t channel_count,
	uint32_t y_weight, uint8_t *dst_row)
{
	uint32_t inv_y = UINT32_C(65536) - y_weight;
#if defined(KIKI_GL_SCALE_SSE2)
	const __m128i zero = _mm_setzero_si128();
	const __m128i wy_v = _mm_set1_epi32((int)y_weight);
	const __m128i iwy_v = _mm_set1_epi32((int)inv_y);
	const __m128i half_v = _mm_set1_epi64x(INT64_C(0x80000000));
	size_t i = 0;
	for (; i + 8u <= channel_count; i += 8u) {
		__m128i t0 = _mm_loadu_si128((const __m128i *)(row0 + i));
		__m128i b0 = _mm_loadu_si128((const __m128i *)(row1 + i));
		__m128i rb0 = _mm_srli_epi64(_mm_add_epi64(_mm_add_epi64(
			_mm_mul_epu32(t0, iwy_v), _mm_mul_epu32(b0, wy_v)), half_v), 32);
		__m128i ga0 = _mm_srli_epi64(_mm_add_epi64(_mm_add_epi64(
			_mm_mul_epu32(_mm_srli_epi64(t0, 32), iwy_v),
			_mm_mul_epu32(_mm_srli_epi64(b0, 32), wy_v)), half_v), 32);
		__m128i px0 = _mm_or_si128(rb0, _mm_slli_epi64(ga0, 32));

		__m128i t1 = _mm_loadu_si128((const __m128i *)(row0 + i + 4u));
		__m128i b1 = _mm_loadu_si128((const __m128i *)(row1 + i + 4u));
		__m128i rb1 = _mm_srli_epi64(_mm_add_epi64(_mm_add_epi64(
			_mm_mul_epu32(t1, iwy_v), _mm_mul_epu32(b1, wy_v)), half_v), 32);
		__m128i ga1 = _mm_srli_epi64(_mm_add_epi64(_mm_add_epi64(
			_mm_mul_epu32(_mm_srli_epi64(t1, 32), iwy_v),
			_mm_mul_epu32(_mm_srli_epi64(b1, 32), wy_v)), half_v), 32);
		__m128i px1 = _mm_or_si128(rb1, _mm_slli_epi64(ga1, 32));

		__m128i p8 = _mm_packus_epi16(_mm_packs_epi32(px0, px1), zero);
		_mm_storel_epi64((__m128i *)(dst_row + i), p8);
	}
	for (; i < channel_count; ++i) {
		dst_row[i] = (uint8_t)(((uint64_t)row0[i] * inv_y +
			(uint64_t)row1[i] * y_weight + UINT64_C(0x80000000)) >> 32);
	}
#elif defined(KIKI_GL_SCALE_NEON)
	const uint64x2_t half_v = vdupq_n_u64(UINT64_C(0x80000000));
	for (size_t i = 0; i < channel_count; i += 4u) {
		uint32x4_t t = vld1q_u32(row0 + i);
		uint32x4_t b = vld1q_u32(row1 + i);
		uint64x2_t lo = vmlal_n_u32(vmlal_n_u32(half_v, vget_low_u32(t), inv_y),
			vget_low_u32(b), y_weight);
		uint64x2_t hi = vmlal_n_u32(vmlal_n_u32(half_v, vget_high_u32(t), inv_y),
			vget_high_u32(b), y_weight);
		uint32x4_t out32 = vcombine_u32(vshrn_n_u64(lo, 32), vshrn_n_u64(hi, 32));
		uint16x4_t out16 = vmovn_u32(out32);
		uint8x8_t out8 = vmovn_u16(vcombine_u16(out16, out16));
		uint32_t pixel = vget_lane_u32(vreinterpret_u32_u8(out8), 0);
		memcpy(dst_row + i, &pixel, 4u);
	}
#else
	for (size_t i = 0; i < channel_count; ++i) {
		dst_row[i] = (uint8_t)(((uint64_t)row0[i] * inv_y +
			(uint64_t)row1[i] * y_weight + UINT64_C(0x80000000)) >> 32);
	}
#endif
}

static int scale_strided_rgba(kiki_gl_renderer_t *renderer,
	const uint8_t *source, uint32_t source_width, uint32_t source_height,
	size_t source_stride_bytes, uint32_t target_width, uint32_t target_height,
	const uint8_t **out_rgba)
{
	size_t target_pixels;
	size_t target_bytes;
	size_t row_channels;
	size_t cache_channels;
	uint8_t *target;
	uint32_t *row_cache;
	scale_rgba_x_tap_t stack_taps[4096];
	scale_rgba_x_tap_t *taps = stack_taps;
	uint32_t cache_y[2] = { UINT32_MAX, UINT32_MAX };

	if (!renderer || !source || !source_width || !source_height ||
		!target_width || !target_height || !out_rgba ||
		source_stride_bytes < (size_t)source_width * 4u ||
		multiply_size(target_width, target_height, &target_pixels) != 0 ||
		multiply_size(target_pixels, 4u, &target_bytes) != 0 ||
		multiply_size(target_width, 4u, &row_channels) != 0 ||
		multiply_size(row_channels, 2u, &cache_channels) != 0) {
		return -1;
	}
	target = ensure_video_scale_scratch(renderer, target_bytes);
	row_cache = ensure_video_scale_row_cache(renderer, cache_channels);
	if (!target || !row_cache)
		return -1;
	if (target_width > 4096u) {
		size_t tap_bytes = 0;
		if (multiply_size(target_width, sizeof(*taps), &tap_bytes) != 0)
			return -1;
		taps = (scale_rgba_x_tap_t *)malloc(tap_bytes);
		if (!taps)
			return -1;
	}
	for (uint32_t x = 0; x < target_width; ++x) {
		uint64_t source_x_fixed = target_width == 1u
			? ((uint64_t)(source_width - 1u) << 15)
			: (uint64_t)x * (source_width - 1u) * UINT64_C(65536) /
				(target_width - 1u);
		uint32_t source_x = (uint32_t)(source_x_fixed >> 16);
		uint32_t next_x = source_x + 1u < source_width
			? source_x + 1u : source_x;
		uint32_t x_weight = (uint32_t)(source_x_fixed & UINT32_C(0xffff));
		taps[x].src_byte_offset = (size_t)source_x * 4u;
		taps[x].next_byte_offset = (size_t)next_x * 4u;
		taps[x].weight = x_weight;
		taps[x].inv_weight = UINT32_C(65536) - x_weight;
	}

	uint32_t *row_buf[2] = { row_cache, row_cache + row_channels };
	for (uint32_t y = 0; y < target_height; ++y) {
		uint64_t source_y_fixed = target_height == 1u
			? ((uint64_t)(source_height - 1u) << 15)
			: (uint64_t)y * (source_height - 1u) * UINT64_C(65536) /
				(target_height - 1u);
		uint32_t source_y = (uint32_t)(source_y_fixed >> 16);
		uint32_t next_y = source_y + 1u < source_height
			? source_y + 1u : source_y;
		uint32_t y_weight = (uint32_t)(source_y_fixed & UINT32_C(0xffff));
		uint8_t *dst_row = target + (size_t)y * row_channels;

		int slot0;
		if (cache_y[0] == source_y) {
			slot0 = 0;
		} else if (cache_y[1] == source_y) {
			slot0 = 1;
		} else {
			slot0 = (cache_y[0] == next_y) ? 1 : 0;
			scale_rgba_row_horizontal(
				source + (size_t)source_y * source_stride_bytes,
				taps, target_width, row_buf[slot0]);
			cache_y[slot0] = source_y;
		}
		if (y_weight == 0u || next_y == source_y) {
			blend_rgba_rows_vertical_zero(row_buf[slot0], row_channels, dst_row);
		} else {
			int slot1;
			if (cache_y[0] == next_y) {
				slot1 = 0;
			} else if (cache_y[1] == next_y) {
				slot1 = 1;
			} else {
				slot1 = 1 - slot0;
				scale_rgba_row_horizontal(
					source + (size_t)next_y * source_stride_bytes,
					taps, target_width, row_buf[slot1]);
				cache_y[slot1] = next_y;
			}
			blend_rgba_rows_vertical(
				row_buf[slot0], row_buf[slot1], row_channels, y_weight, dst_row);
		}
	}
	if (taps != stack_taps)
		free(taps);
	*out_rgba = target;
	return 0;
}

static int pad_strided_rgba(kiki_gl_renderer_t *renderer,
	const uint8_t *source, uint32_t source_width, uint32_t source_height,
	size_t source_stride_bytes, uint32_t target_width, uint32_t target_height,
	const uint8_t **out_rgba)
{
	size_t target_pixels;
	size_t target_bytes;
	size_t source_row_bytes;
	size_t target_row_bytes;
	size_t pad_bytes;
	uint8_t *target;
	uint32_t y;

	if (!renderer || !source || !source_width || !source_height ||
		!target_width || !target_height || !out_rgba ||
		source_width > target_width || source_height != target_height ||
		multiply_size(target_width, target_height, &target_pixels) != 0 ||
		multiply_size(target_pixels, 4u, &target_bytes) != 0 ||
		multiply_size(source_width, 4u, &source_row_bytes) != 0 ||
		multiply_size(target_width, 4u, &target_row_bytes) != 0 ||
		source_stride_bytes < source_row_bytes) {
		return -1;
	}
	target = ensure_video_scale_scratch(renderer, target_bytes);
	if (!target)
		return -1;
	pad_bytes = target_row_bytes - source_row_bytes;
	for (y = 0; y < source_height; ++y) {
		uint8_t *dst_row = target + (size_t)y * target_row_bytes;
		memcpy(dst_row, source + (size_t)y * source_stride_bytes, source_row_bytes);
		if (pad_bytes)
			memset(dst_row + source_row_bytes, 0, pad_bytes);
	}
	*out_rgba = target;
	return 0;
}

static void save_pending_guest_errors(kiki_gl_renderer_t *renderer);

static GLenum drain_internal_gl_errors(kiki_gl_renderer_t *renderer)
{
	GLenum first = 0;
	for (uint32_t i = 0; i < 16u; ++i) {
		GLenum error = renderer->gl.glGetError();
		if (error == 0)
			break;
		if (first == 0)
			first = error;
	}
	return first;
}

#if defined(__linux__) || defined(__APPLE__)
static int video_blit_fence_sync_available(const kiki_gl_renderer_t *renderer)
{
	return renderer->gl.glFenceSync && renderer->gl.glWaitSync &&
		renderer->gl.glClientWaitSync && renderer->gl.glDeleteSync;
}

static int finish_video_context(kiki_gl_renderer_t *renderer)
{
	if (!renderer || renderer->display == EGL_NO_DISPLAY ||
	    renderer->video_context == EGL_NO_CONTEXT ||
	    renderer->video_surface == EGL_NO_SURFACE)
		return 0;
	EGLContext saved_context = renderer->egl.eglGetCurrentContext();
	if (saved_context == renderer->video_context) {
		renderer->gl.glFinish();
		return 1;
	}
	EGLSurface saved_draw = renderer->egl.eglGetCurrentSurface(EGL_DRAW);
	EGLSurface saved_read = renderer->egl.eglGetCurrentSurface(EGL_READ);
	if (!renderer->egl.eglMakeCurrent(renderer->display,
		renderer->video_surface, renderer->video_surface,
		renderer->video_context))
		return 0;
	renderer->gl.glFinish();
	(void)renderer->egl.eglMakeCurrent(
		renderer->display, saved_draw, saved_read, saved_context);
	return 1;
}

static void retire_pending_video_blit_slot(kiki_gl_renderer_t *renderer,
	kiki_gl_pending_video_blit_t *slot)
{
	if (!slot || !slot->active)
		return;
	if (slot->fence && renderer->gl.glDeleteSync)
		renderer->gl.glDeleteSync(slot->fence);
	if (slot->image != EGL_NO_IMAGE_KHR &&
		renderer->egl.eglDestroyImageKHR &&
		renderer->display != EGL_NO_DISPLAY) {
		(void)renderer->egl.eglDestroyImageKHR(
			renderer->display, slot->image);
	}
	if (slot->view._slot && renderer->config.video_manager) {
		kiki_video_manager_unlock_frame(
			renderer->config.video_manager, &slot->view);
	}
	memset(slot, 0, sizeof(*slot));
	if (renderer->pending_video_blit_count > 0u)
		--renderer->pending_video_blit_count;
}

static void reap_pending_video_blits(kiki_gl_renderer_t *renderer,
	int drain_all)
{
	if (!renderer || renderer->pending_video_blit_count == 0u)
		return;
	int video_context_finished = 0;
	for (uint32_t i = 0u; i < KIKI_GL_PENDING_VIDEO_BLIT_CAPACITY; ++i) {
		kiki_gl_pending_video_blit_t *slot = &renderer->pending_video_blits[i];
		if (!slot->active)
			continue;
		int confirmed = video_context_finished;
		if (!confirmed && slot->fence && renderer->gl.glClientWaitSync) {
			if (drain_all) {
				GLenum wait = renderer->gl.glClientWaitSync(
					slot->fence, GL_SYNC_FLUSH_COMMANDS_BIT,
					KIKI_GL_CAPTURE_DRAIN_TIMEOUT_NS);
				if (wait == GL_ALREADY_SIGNALED ||
				    wait == GL_CONDITION_SATISFIED) {
					confirmed = 1;
				} else if (finish_video_context(renderer)) {
					video_context_finished = 1;
					confirmed = 1;
				}
			} else {
				GLenum wait = renderer->gl.glClientWaitSync(
					slot->fence, 0u, 0u);
				if (wait == GL_ALREADY_SIGNALED ||
				    wait == GL_CONDITION_SATISFIED) {
					confirmed = 1;
				} else if (wait == GL_TIMEOUT_EXPIRED) {
					continue;
				} else if (finish_video_context(renderer)) {
					video_context_finished = 1;
					confirmed = 1;
				} else {
					/* Wait failed and producer context could not be finished;
					 * keep the frame pinned rather than releasing early. */
					continue;
				}
			}
		} else if (!confirmed) {
			if (finish_video_context(renderer)) {
				video_context_finished = 1;
				confirmed = 1;
			}
		}
		if (confirmed)
			retire_pending_video_blit_slot(renderer, slot);
	}
}

static void enqueue_pending_video_blit(kiki_gl_renderer_t *renderer,
	GLsync fence, EGLImageKHR image, kiki_video_frame_view_t *view)
{
	reap_pending_video_blits(renderer, 0);
	kiki_gl_pending_video_blit_t *target = NULL;
	kiki_gl_pending_video_blit_t *oldest = NULL;
	for (uint32_t i = 0u; i < KIKI_GL_PENDING_VIDEO_BLIT_CAPACITY; ++i) {
		kiki_gl_pending_video_blit_t *slot = &renderer->pending_video_blits[i];
		if (!slot->active) {
			target = slot;
			break;
		}
		if (!oldest || slot->seq < oldest->seq)
			oldest = slot;
	}
	if (!target) {
		int confirmed = 0;
		if (oldest && oldest->fence && renderer->gl.glClientWaitSync) {
			GLenum wait = renderer->gl.glClientWaitSync(
				oldest->fence, GL_SYNC_FLUSH_COMMANDS_BIT,
				KIKI_GL_CAPTURE_DRAIN_TIMEOUT_NS);
			if (wait == GL_ALREADY_SIGNALED ||
			    wait == GL_CONDITION_SATISFIED)
				confirmed = 1;
		}
		if (!confirmed && finish_video_context(renderer))
			confirmed = 1;
		if (confirmed) {
			retire_pending_video_blit_slot(renderer, oldest);
			target = oldest;
		} else {
			/* Could not confirm producer completion: only unlock the incoming
			 * view if finish_video_context succeeds; otherwise keep it pinned
			 * (fail closed) rather than permitting GPU use-after-free. */
			if (finish_video_context(renderer)) {
				if (fence && renderer->gl.glDeleteSync)
					renderer->gl.glDeleteSync(fence);
				if (image != EGL_NO_IMAGE_KHR &&
				    renderer->egl.eglDestroyImageKHR &&
				    renderer->display != EGL_NO_DISPLAY)
					(void)renderer->egl.eglDestroyImageKHR(
						renderer->display, image);
				if (view && view->_slot && renderer->config.video_manager)
					kiki_video_manager_unlock_frame(
						renderer->config.video_manager, view);
			} else if (view) {
				memset(view, 0, sizeof(*view));
			}
			return;
		}
	}
	target->fence = fence;
	target->image = image;
	target->view = *view;
	memset(view, 0, sizeof(*view));
	target->seq = ++renderer->pending_video_blit_seq;
	target->active = 1;
	++renderer->pending_video_blit_count;
}
#endif

#if defined(__linux__)
static void append_egl_attribute(EGLint *attributes, size_t *count,
	EGLint name, EGLint value)
{
	attributes[(*count)++] = name;
	attributes[(*count)++] = value;
}

static int convert_dmabuf_video_frame(kiki_gl_renderer_t *renderer,
	const kiki_video_dmabuf_frame_t *frame, kiki_gl_video_texture_t *state,
	uint32_t requested_width, uint32_t requested_height,
	GLsync *out_fence, EGLImageKHR *out_image)
{
	static const EGLint plane_fd[] = {
		EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
	};
	static const EGLint plane_offset[] = {
		EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT,
	};
	static const EGLint plane_pitch[] = {
		EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
	};
	static const EGLint modifier_low[] = {
		EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT,
		EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
	};
	static const EGLint modifier_high[] = {
		EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT,
		EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT,
	};
	EGLint attributes[48];
	size_t attribute_count = 0;
	EGLContext saved_context;
	EGLSurface saved_draw;
	EGLSurface saved_read;
	EGLImageKHR image = EGL_NO_IMAGE_KHR;
	GLsync guest_read_fence = NULL;
	GLsync fence = NULL;
	EGLint egl_color_space;
	EGLint egl_range;
	EGLint horizontal_siting;
	EGLint vertical_siting;
	uint32_t index;
	int current = 0;
	int success = 0;
	int deferred = 0;

	if (out_fence)
		*out_fence = NULL;
	if (out_image)
		*out_image = EGL_NO_IMAGE_KHR;

	if (!renderer->dmabuf_video_available || !frame || !state ||
		!state->texture || frame->fourcc != UINT32_C(0x3231564e) ||
		frame->plane_count != 2 || frame->width == 0 || frame->height == 0) {
		return -1;
	}
	switch (frame->color_space) {
	case KIKI_VIDEO_YUV_COLOR_SPACE_BT709:
		egl_color_space = EGL_ITU_REC709_EXT;
		break;
	case KIKI_VIDEO_YUV_COLOR_SPACE_BT2020:
		egl_color_space = EGL_ITU_REC2020_EXT;
		break;
	default:
		egl_color_space = EGL_ITU_REC601_EXT;
		break;
	}
	egl_range = frame->sample_range == KIKI_VIDEO_YUV_RANGE_FULL
		? EGL_YUV_FULL_RANGE_EXT : EGL_YUV_NARROW_RANGE_EXT;
	horizontal_siting = frame->horizontal_siting ==
		KIKI_VIDEO_CHROMA_SITING_HALF
		? EGL_YUV_CHROMA_SITING_0_5_EXT : EGL_YUV_CHROMA_SITING_0_EXT;
	vertical_siting = frame->vertical_siting ==
		KIKI_VIDEO_CHROMA_SITING_HALF
		? EGL_YUV_CHROMA_SITING_0_5_EXT : EGL_YUV_CHROMA_SITING_0_EXT;
	append_egl_attribute(attributes, &attribute_count,
		EGL_WIDTH, (EGLint)frame->width);
	append_egl_attribute(attributes, &attribute_count,
		EGL_HEIGHT, (EGLint)frame->height);
	append_egl_attribute(attributes, &attribute_count,
		EGL_LINUX_DRM_FOURCC_EXT, (EGLint)frame->fourcc);
	for (index = 0; index < frame->plane_count; ++index) {
		const kiki_video_dmabuf_plane_t *plane = &frame->planes[index];
		if (plane->fd < 0 || plane->pitch == 0 || plane->pitch > INT32_MAX ||
			plane->offset > INT32_MAX) {
			return -1;
		}
		append_egl_attribute(attributes, &attribute_count,
			plane_fd[index], plane->fd);
		append_egl_attribute(attributes, &attribute_count,
			plane_offset[index], (EGLint)plane->offset);
		append_egl_attribute(attributes, &attribute_count,
			plane_pitch[index], (EGLint)plane->pitch);
		if (plane->modifier != KIKI_VIDEO_DMABUF_MODIFIER_INVALID) {
			append_egl_attribute(attributes, &attribute_count,
				modifier_low[index], (EGLint)(uint32_t)plane->modifier);
			append_egl_attribute(attributes, &attribute_count,
				modifier_high[index],
				(EGLint)(uint32_t)(plane->modifier >> 32));
		}
	}
	append_egl_attribute(attributes, &attribute_count,
		EGL_YUV_COLOR_SPACE_HINT_EXT, egl_color_space);
	append_egl_attribute(attributes, &attribute_count,
		EGL_SAMPLE_RANGE_HINT_EXT, egl_range);
	append_egl_attribute(attributes, &attribute_count,
		EGL_YUV_CHROMA_HORIZONTAL_SITING_HINT_EXT, horizontal_siting);
	append_egl_attribute(attributes, &attribute_count,
		EGL_YUV_CHROMA_VERTICAL_SITING_HINT_EXT, vertical_siting);
	attributes[attribute_count++] = EGL_NONE;
	saved_context = renderer->egl.eglGetCurrentContext();
	saved_draw = renderer->egl.eglGetCurrentSurface(EGL_DRAW);
	saved_read = renderer->egl.eglGetCurrentSurface(EGL_READ);
	/* Always order the next overwrite of state->texture after any queued guest
	 * draws or subimage updates still referencing the shared texture. */
	if (saved_context != EGL_NO_CONTEXT) {
		if (video_blit_fence_sync_available(renderer)) {
			save_pending_guest_errors(renderer);
			guest_read_fence = renderer->gl.glFenceSync(
				GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
			GLenum fence_err = drain_internal_gl_errors(renderer);
			if (guest_read_fence && fence_err == 0) {
				renderer->gl.glFlush();
			} else {
				if (guest_read_fence) {
					renderer->gl.glDeleteSync(guest_read_fence);
					guest_read_fence = NULL;
				}
				renderer->gl.glFinish();
			}
		} else {
			renderer->gl.glFinish();
		}
	}
	if (!renderer->egl.eglMakeCurrent(renderer->display,
		renderer->video_surface, renderer->video_surface,
		renderer->video_context)) {
		if (guest_read_fence && renderer->gl.glDeleteSync)
			renderer->gl.glDeleteSync(guest_read_fence);
		return -1;
	}
	current = 1;
	for (index = 0; index < 16u; ++index) {
		if (renderer->gl.glGetError() == 0) {
			break;
		}
	}
	if (index == 16u) {
		if (guest_read_fence && renderer->gl.glDeleteSync) {
			renderer->gl.glDeleteSync(guest_read_fence);
			guest_read_fence = NULL;
		}
		goto done;
	}
	if (guest_read_fence) {
		renderer->gl.glWaitSync(guest_read_fence, 0u, GL_TIMEOUT_IGNORED);
		GLenum wait_err = renderer->gl.glGetError();
		renderer->gl.glDeleteSync(guest_read_fence);
		guest_read_fence = NULL;
		if (wait_err != 0) {
			/* Server-side wait failed: fall back to finishing guest context. */
			if (!renderer->egl.eglMakeCurrent(renderer->display,
				saved_draw, saved_read, saved_context)) {
				current = 0;
				goto done;
			}
			renderer->gl.glFinish();
			if (!renderer->egl.eglMakeCurrent(renderer->display,
				renderer->video_surface, renderer->video_surface,
				renderer->video_context)) {
				current = 0;
				goto done;
			}
		}
	}
	image = renderer->egl.eglCreateImageKHR(renderer->display,
		EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, attributes);
	if (image == EGL_NO_IMAGE_KHR) {
		goto done;
	}
	renderer->gl.glActiveTexture(GL_TEXTURE0);
	renderer->gl.glBindTexture(
		GL_TEXTURE_EXTERNAL_OES, renderer->video_external_texture);
	renderer->gl.glEGLImageTargetTexture2DOES(
		GL_TEXTURE_EXTERNAL_OES, image);
	renderer->gl.glBindTexture(GL_TEXTURE_2D, state->texture);
	if (!state->native_copy ||
		state->storage_width != requested_width ||
		state->storage_height != requested_height ||
		state->storage_internal_format != GL_RGBA8) {
		renderer->gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
			(GLsizei)requested_width, (GLsizei)requested_height, 0,
			GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		if (renderer->gl.glGetError() != 0) {
			state->storage_width = 0;
			state->storage_height = 0;
			state->storage_internal_format = 0;
			goto done;
		}
		state->storage_width = requested_width;
		state->storage_height = requested_height;
		state->storage_internal_format = GL_RGBA8;
	}
	renderer->gl.glBindFramebuffer(
		GL_FRAMEBUFFER, renderer->video_framebuffer);
	renderer->gl.glFramebufferTexture2D(GL_FRAMEBUFFER,
		GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, state->texture, 0);
	if (renderer->gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) !=
		GL_FRAMEBUFFER_COMPLETE) {
		goto done;
	}
	if (frame->width < requested_width &&
		frame->height == requested_height) {
		renderer->gl.glViewport(0, 0,
			(GLsizei)requested_width, (GLsizei)requested_height);
		renderer->gl.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		renderer->gl.glClear(GL_COLOR_BUFFER_BIT);
	}
	renderer->gl.glViewport(0, 0,
		(GLsizei)(frame->width < requested_width &&
			frame->height == requested_height
			? frame->width : requested_width),
		(GLsizei)requested_height);
	renderer->gl.glUseProgram(renderer->video_program);
	renderer->gl.glUniform1i(renderer->video_sampler_location, 0);
	renderer->gl.glBindVertexArray(renderer->video_vertex_array);
	renderer->gl.glDrawArrays(GL_TRIANGLES, 0, 3);
	/* Validate the draw itself separately from cross-context fence setup so a
	 * blit failure is never masked by fallback and a sync failure never fails
	 * an otherwise valid copy. */
	if (renderer->gl.glGetError() != 0) {
		renderer->gl.glFinish();
		success = 0;
		goto done;
	}
	if (out_fence && out_image && video_blit_fence_sync_available(renderer)) {
		fence = renderer->gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
		if (fence) {
			renderer->gl.glFlush();
			if (renderer->gl.glGetError() == 0) {
				deferred = 1;
			} else {
				renderer->gl.glDeleteSync(fence);
				fence = NULL;
			}
		} else {
			(void)renderer->gl.glGetError();
		}
	}
	if (!deferred) {
		renderer->gl.glFinish();
		(void)renderer->gl.glGetError();
	}
	success = 1;

done:
	if (image != EGL_NO_IMAGE_KHR && !deferred) {
		if (!success) {
			renderer->gl.glFinish();
		}
		(void)renderer->egl.eglDestroyImageKHR(renderer->display, image);
		image = EGL_NO_IMAGE_KHR;
	}
	if (current && !renderer->egl.eglMakeCurrent(
		renderer->display, saved_draw, saved_read, saved_context)) {
		success = 0;
		if (deferred) {
			/* Only release deferred image/frame if producer completion is
			 * confirmed; otherwise return fence/image so caller keeps the
			 * DMA-BUF pinned until producer teardown. */
			if (renderer->egl.eglGetCurrentContext() == renderer->video_context ||
			    renderer->egl.eglMakeCurrent(renderer->display,
			        renderer->video_surface, renderer->video_surface,
			        renderer->video_context)) {
				renderer->gl.glFinish();
				if (fence && renderer->gl.glDeleteSync)
					renderer->gl.glDeleteSync(fence);
				if (image != EGL_NO_IMAGE_KHR)
					(void)renderer->egl.eglDestroyImageKHR(
						renderer->display, image);
				fence = NULL;
				image = EGL_NO_IMAGE_KHR;
				deferred = 0;
			} else {
				*out_fence = fence;
				*out_image = image;
				deferred = 0;
			}
		}
	}
	if (deferred && success) {
		save_pending_guest_errors(renderer);
		renderer->gl.glWaitSync(fence, 0u, GL_TIMEOUT_IGNORED);
		if (drain_internal_gl_errors(renderer) != 0) {
			if (finish_video_context(renderer)) {
				renderer->gl.glDeleteSync(fence);
				if (image != EGL_NO_IMAGE_KHR)
					(void)renderer->egl.eglDestroyImageKHR(
						renderer->display, image);
			} else {
				success = 0;
				*out_fence = fence;
				*out_image = image;
			}
			fence = NULL;
			image = EGL_NO_IMAGE_KHR;
			deferred = 0;
		} else {
			*out_fence = fence;
			*out_image = image;
		}
	}
	return success ? 0 : -1;
}
#endif

#if defined(__APPLE__)
static int convert_iosurface_video_frame(kiki_gl_renderer_t *renderer,
	const kiki_video_iosurface_frame_t *frame, kiki_gl_video_texture_t *state,
	uint32_t requested_width, uint32_t requested_height, GLsync *out_fence)
{
	EGLSurface pbuffer = EGL_NO_SURFACE;
	EGLContext saved_context;
	EGLSurface saved_draw;
	EGLSurface saved_read;
	GLsync guest_read_fence = NULL;
	GLsync fence = NULL;
	int bound = 0;
	int current = 0;
	int success = 0;
	int deferred = 0;
	uint32_t index;

	if (out_fence)
		*out_fence = NULL;

	if (!renderer->iosurface_video_available || !frame->surface ||
		!frame->width || !frame->height) {
		return -1;
	}
	saved_context = renderer->egl.eglGetCurrentContext();
	saved_draw = renderer->egl.eglGetCurrentSurface(EGL_DRAW);
	saved_read = renderer->egl.eglGetCurrentSurface(EGL_READ);
	if (saved_context != EGL_NO_CONTEXT) {
		if (video_blit_fence_sync_available(renderer)) {
			save_pending_guest_errors(renderer);
			guest_read_fence = renderer->gl.glFenceSync(
				GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
			GLenum fence_err = drain_internal_gl_errors(renderer);
			if (guest_read_fence && fence_err == 0) {
				renderer->gl.glFlush();
			} else {
				if (guest_read_fence) {
					renderer->gl.glDeleteSync(guest_read_fence);
					guest_read_fence = NULL;
				}
				renderer->gl.glFinish();
			}
		} else {
			renderer->gl.glFinish();
		}
	}
	if (!renderer->egl.eglMakeCurrent(renderer->display,
		renderer->video_surface, renderer->video_surface,
		renderer->video_context)) {
		if (guest_read_fence && renderer->gl.glDeleteSync)
			renderer->gl.glDeleteSync(guest_read_fence);
		return -1;
	}
	current = 1;
	for (index = 0; index < 16u; ++index) {
		if (renderer->gl.glGetError() == 0) {
			break;
		}
	}
	if (guest_read_fence) {
		renderer->gl.glWaitSync(guest_read_fence, 0u, GL_TIMEOUT_IGNORED);
		GLenum wait_err = renderer->gl.glGetError();
		renderer->gl.glDeleteSync(guest_read_fence);
		guest_read_fence = NULL;
		if (wait_err != 0) {
			if (!renderer->egl.eglMakeCurrent(renderer->display,
				saved_draw, saved_read, saved_context)) {
				current = 0;
				goto done;
			}
			renderer->gl.glFinish();
			if (!renderer->egl.eglMakeCurrent(renderer->display,
				renderer->video_surface, renderer->video_surface,
				renderer->video_context)) {
				current = 0;
				goto done;
			}
		}
	}
	pbuffer = acquire_iosurface_pbuffer(renderer, frame->surface,
		frame->width, frame->height);
	if (pbuffer == EGL_NO_SURFACE) {
		goto done;
	}
	renderer->gl.glActiveTexture(GL_TEXTURE0);
	renderer->gl.glBindTexture(
		GL_TEXTURE_RECTANGLE_ANGLE, renderer->video_rect_texture);
	if (!renderer->egl.eglBindTexImage(
		renderer->display, pbuffer, EGL_BACK_BUFFER)) {
		goto done;
	}
	bound = 1;
	renderer->gl.glBindTexture(GL_TEXTURE_2D, state->texture);
	if (!state->native_copy ||
		state->storage_width != requested_width ||
		state->storage_height != requested_height ||
		state->storage_internal_format != GL_RGBA8) {
		renderer->gl.glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8,
			(GLsizei)requested_width, (GLsizei)requested_height, 0,
			GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		if (renderer->gl.glGetError() != 0) {
			state->storage_width = 0;
			state->storage_height = 0;
			state->storage_internal_format = 0;
			goto done;
		}
		state->storage_width = requested_width;
		state->storage_height = requested_height;
		state->storage_internal_format = GL_RGBA8;
	}
	renderer->gl.glBindFramebuffer(
		GL_FRAMEBUFFER, renderer->video_framebuffer);
	renderer->gl.glFramebufferTexture2D(GL_FRAMEBUFFER,
		GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, state->texture, 0);
	if (renderer->gl.glCheckFramebufferStatus(GL_FRAMEBUFFER) !=
		GL_FRAMEBUFFER_COMPLETE) {
		goto done;
	}
	if (frame->width < requested_width &&
		frame->height == requested_height) {
		renderer->gl.glViewport(0, 0,
			(GLsizei)requested_width, (GLsizei)requested_height);
		renderer->gl.glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
		renderer->gl.glClear(GL_COLOR_BUFFER_BIT);
	}
	renderer->gl.glViewport(0, 0,
		(GLsizei)(frame->width < requested_width &&
			frame->height == requested_height
			? frame->width : requested_width),
		(GLsizei)requested_height);
	renderer->gl.glActiveTexture(GL_TEXTURE0);
	renderer->gl.glBindTexture(
		GL_TEXTURE_RECTANGLE_ANGLE, renderer->video_rect_texture);
	renderer->gl.glUseProgram(renderer->video_program);
	renderer->gl.glUniform1i(renderer->video_sampler_location, 0);
	renderer->gl.glUniform2f(renderer->video_size_location,
		(float)frame->width, (float)frame->height);
	renderer->gl.glBindVertexArray(renderer->video_vertex_array);
	renderer->gl.glDrawArrays(GL_TRIANGLES, 0, 3);
	/* Validate the draw separately from fence setup so a blit failure is never
	 * masked and a sync creation error cleanly falls back to glFinish. */
	if (renderer->gl.glGetError() != 0) {
		renderer->gl.glFinish();
		success = 0;
		goto done;
	}
	if (out_fence && video_blit_fence_sync_available(renderer)) {
		fence = renderer->gl.glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0u);
		if (fence) {
			renderer->gl.glFlush();
			if (renderer->gl.glGetError() == 0) {
				deferred = 1;
			} else {
				renderer->gl.glDeleteSync(fence);
				fence = NULL;
			}
		} else {
			(void)renderer->gl.glGetError();
		}
	}
	if (!deferred) {
		renderer->gl.glFinish();
		(void)renderer->gl.glGetError();
	}
	success = 1;

done:
	if (bound) {
		renderer->gl.glActiveTexture(GL_TEXTURE0);
		renderer->gl.glBindTexture(
			GL_TEXTURE_RECTANGLE_ANGLE, renderer->video_rect_texture);
		(void)renderer->egl.eglReleaseTexImage(
			renderer->display, pbuffer, EGL_BACK_BUFFER);
	}
	if (current && !renderer->egl.eglMakeCurrent(
		renderer->display, saved_draw, saved_read, saved_context)) {
		success = 0;
		if (deferred) {
			if (renderer->egl.eglGetCurrentContext() == renderer->video_context ||
			    renderer->egl.eglMakeCurrent(renderer->display,
			        renderer->video_surface, renderer->video_surface,
			        renderer->video_context)) {
				renderer->gl.glFinish();
				if (fence && renderer->gl.glDeleteSync)
					renderer->gl.glDeleteSync(fence);
				fence = NULL;
				deferred = 0;
			} else {
				*out_fence = fence;
				deferred = 0;
			}
		}
	}
	if (deferred && success) {
		save_pending_guest_errors(renderer);
		renderer->gl.glWaitSync(fence, 0u, GL_TIMEOUT_IGNORED);
		if (drain_internal_gl_errors(renderer) != 0) {
			if (finish_video_context(renderer)) {
				renderer->gl.glDeleteSync(fence);
			} else {
				success = 0;
				*out_fence = fence;
			}
			fence = NULL;
			deferred = 0;
		} else {
			*out_fence = fence;
		}
	}
	return success ? 0 : -1;
}
#endif

static kiki_video_status_t lock_video_request(kiki_gl_renderer_t *renderer,
	const struct gl_payload_tex_image_2d_video_stream *request,
	kiki_video_frame_view_t *view)
{
	if (!renderer->config.video_manager)
		return KIKI_VIDEO_STATUS_BACKEND_UNAVAILABLE;
	if (request->stream_cookie)
		return kiki_video_manager_lock_present_frame(
			renderer->config.video_manager, request->stream_cookie,
			monotonic_microseconds() * UINT64_C(1000),
			(uint32_t)request->requested_width,
			(uint32_t)request->requested_height, view);
	return kiki_video_manager_lock_frame(renderer->config.video_manager,
		0, request->token, (uint32_t)request->requested_width,
		(uint32_t)request->requested_height, view);
}

static void queue_pending_guest_error(
	kiki_gl_renderer_t *renderer, GLenum error)
{
	if (error == 0)
		return;
	for (uint32_t i = 0; i < renderer->pending_guest_error_count; ++i) {
		uint32_t slot = (renderer->pending_guest_error_head + i) & 15u;
		if (renderer->pending_guest_errors[slot] == error)
			return;
	}
	if (renderer->pending_guest_error_count < 16u) {
		uint32_t slot = (renderer->pending_guest_error_head +
			renderer->pending_guest_error_count) & 15u;
		renderer->pending_guest_errors[slot] = error;
		renderer->pending_guest_error_count++;
	}
}

static void save_pending_guest_errors(kiki_gl_renderer_t *renderer)
{
	for (uint32_t i = 0; i < 16u; ++i) {
		GLenum error = renderer->gl.glGetError();
		if (error == 0)
			break;
		queue_pending_guest_error(renderer, error);
	}
}

static GLenum take_internal_gl_error(kiki_gl_renderer_t *renderer)
{
	GLenum first = 0;
	for (uint32_t i = 0; i < 16u; ++i) {
		GLenum error = renderer->gl.glGetError();
		if (error == 0)
			break;
		if (first == 0)
			first = error;
		queue_pending_guest_error(renderer, error);
	}
	return first;
}

static int ensure_bc_demote_program(kiki_gl_renderer_t *renderer)
{
	if (renderer->bc_demote_program && renderer->bc_demote_vao)
		return 0;
	static const char *vs_src =
		"#version 300 es\n"
		"void main() {\n"
		"  vec2 p = vec2((gl_VertexID == 1) ? 3.0 : -1.0,\n"
		"                (gl_VertexID == 2) ? 3.0 : -1.0);\n"
		"  gl_Position = vec4(p, 0.0, 1.0);\n"
		"}\n";
	static const char *fs_src =
		"#version 300 es\n"
		"precision highp float;\n"
		"uniform sampler2D u_tex;\n"
		"uniform int u_lod;\n"
		"out vec4 o_color;\n"
		"void main() {\n"
		"  o_color = texelFetch(u_tex, ivec2(gl_FragCoord.xy), u_lod);\n"
		"}\n";
	GLuint vs = renderer->gl.glCreateShader(GL_VERTEX_SHADER);
	GLuint fs = renderer->gl.glCreateShader(GL_FRAGMENT_SHADER);
	GLuint prog = renderer->gl.glCreateProgram();
	if (!vs || !fs || !prog) {
		if (vs) renderer->gl.glDeleteShader(vs);
		if (fs) renderer->gl.glDeleteShader(fs);
		if (prog) renderer->gl.glDeleteProgram(prog);
		return -1;
	}
	renderer->gl.glShaderSource(vs, 1, &vs_src, NULL);
	renderer->gl.glCompileShader(vs);
	renderer->gl.glShaderSource(fs, 1, &fs_src, NULL);
	renderer->gl.glCompileShader(fs);
	GLint vs_ok = 0, fs_ok = 0, link_ok = 0;
	renderer->gl.glGetShaderiv(vs, GL_COMPILE_STATUS, &vs_ok);
	renderer->gl.glGetShaderiv(fs, GL_COMPILE_STATUS, &fs_ok);
	if (vs_ok == GL_TRUE && fs_ok == GL_TRUE) {
		renderer->gl.glAttachShader(prog, vs);
		renderer->gl.glAttachShader(prog, fs);
		renderer->gl.glLinkProgram(prog);
		renderer->gl.glGetProgramiv(prog, GL_LINK_STATUS, &link_ok);
	}
	renderer->gl.glDeleteShader(vs);
	renderer->gl.glDeleteShader(fs);
	if (link_ok != GL_TRUE) {
		renderer->gl.glDeleteProgram(prog);
		return -1;
	}
	GLuint vao = 0;
	renderer->gl.glGenVertexArrays(1, &vao);
	if (!vao) {
		renderer->gl.glDeleteProgram(prog);
		return -1;
	}
	renderer->bc_demote_program = prog;
	renderer->bc_demote_vao = vao;
	renderer->bc_demote_tex_location =
		renderer->gl.glGetUniformLocation(prog, "u_tex");
	renderer->bc_demote_lod_location =
		renderer->gl.glGetUniformLocation(prog, "u_lod");
	return 0;
}

/* Convert all mutable native-BC mip levels of a 2D texture back into RGBA8
 * without losing existing texels, so operations that GLES forbids on compressed
 * storage (glGenerateMipmap, glTexSubImage2D, unaligned compressed sub-updates,
 * or mixed-format redefinition) preserve the prior RGBA-decoded shim behavior. */
static int demote_native_bc_texture_to_rgba(
	kiki_gl_renderer_t *renderer, GLenum target, GLuint texture)
{
	if (target != GL_TEXTURE_2D || !texture)
		return 0;
	kiki_gl_texture_storage_t *levels[16];
	uint32_t level_count = 0;
	uint32_t tex_bucket = texture_storage_tex_bucket(texture);
	for (uint16_t idx = renderer->texture_storage_tex_buckets[tex_bucket];
	     idx != KIKI_GL_TEXTURE_STORAGE_NONE;
	     idx = renderer->texture_storage[idx].tex_next) {
		kiki_gl_texture_storage_t *entry = &renderer->texture_storage[idx];
		if (entry->target == target && entry->texture == texture &&
		    entry->compressed_native) {
			if (entry->immutable)
				return -1;
			if (level_count < 16u && entry->width > 0 && entry->height > 0)
				levels[level_count++] = entry;
		}
	}
	if (level_count == 0)
		return 0;

	save_pending_guest_errors(renderer);
	if (ensure_bc_demote_program(renderer) != 0)
		return -1;
	if (!renderer->scratch_framebuffer)
		renderer->gl.glGenFramebuffers(1, &renderer->scratch_framebuffer);
	if (!renderer->scratch_framebuffer)
		return -1;

	uint8_t *rgba_levels[16] = { 0 };
	GLint prev_draw_fbo = 0, prev_read_fbo = 0, prev_program = 0, prev_vao = 0;
	GLint prev_viewport[4] = { 0 }, prev_active_tex = GL_TEXTURE0, prev_tex0 = 0;
	GLint prev_pack_buf = 0, prev_pack_align = 4, prev_pack_row = 0;
	GLint prev_pack_skip_rows = 0, prev_pack_skip_pixels = 0;
	GLboolean prev_color_mask[4] = { GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE };
	renderer->gl.glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &prev_draw_fbo);
	renderer->gl.glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &prev_read_fbo);
	renderer->gl.glGetIntegerv(GL_CURRENT_PROGRAM, &prev_program);
	renderer->gl.glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prev_vao);
	renderer->gl.glGetIntegerv(GL_VIEWPORT, prev_viewport);
	renderer->gl.glGetIntegerv(GL_ACTIVE_TEXTURE, &prev_active_tex);
	renderer->gl.glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &prev_pack_buf);
	renderer->gl.glGetIntegerv(GL_PACK_ALIGNMENT, &prev_pack_align);
	renderer->gl.glGetIntegerv(GL_PACK_ROW_LENGTH, &prev_pack_row);
	renderer->gl.glGetIntegerv(GL_PACK_SKIP_ROWS, &prev_pack_skip_rows);
	renderer->gl.glGetIntegerv(GL_PACK_SKIP_PIXELS, &prev_pack_skip_pixels);
	renderer->gl.glGetBooleanv(GL_COLOR_WRITEMASK, prev_color_mask);
	GLboolean prev_scissor = renderer->gl.glIsEnabled(GL_SCISSOR_TEST);
	GLboolean prev_blend = renderer->gl.glIsEnabled(GL_BLEND);
	GLboolean prev_depth = renderer->gl.glIsEnabled(GL_DEPTH_TEST);
	GLboolean prev_stencil = renderer->gl.glIsEnabled(GL_STENCIL_TEST);
	GLboolean prev_cull = renderer->gl.glIsEnabled(GL_CULL_FACE);
	GLboolean prev_discard = renderer->gl.glIsEnabled(GL_RASTERIZER_DISCARD);

	renderer->gl.glActiveTexture(GL_TEXTURE0);
	renderer->gl.glGetIntegerv(GL_TEXTURE_BINDING_2D, &prev_tex0);
	if (prev_scissor) renderer->gl.glDisable(GL_SCISSOR_TEST);
	if (prev_blend) renderer->gl.glDisable(GL_BLEND);
	if (prev_depth) renderer->gl.glDisable(GL_DEPTH_TEST);
	if (prev_stencil) renderer->gl.glDisable(GL_STENCIL_TEST);
	if (prev_cull) renderer->gl.glDisable(GL_CULL_FACE);
	if (prev_discard) renderer->gl.glDisable(GL_RASTERIZER_DISCARD);
	renderer->gl.glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	if (prev_pack_buf) renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
	renderer->gl.glPixelStorei(GL_PACK_ALIGNMENT, 1);
	renderer->gl.glPixelStorei(GL_PACK_ROW_LENGTH, 0);
	renderer->gl.glPixelStorei(GL_PACK_SKIP_ROWS, 0);
	renderer->gl.glPixelStorei(GL_PACK_SKIP_PIXELS, 0);

	GLuint temp_rt = 0;
	renderer->gl.glGenTextures(1, &temp_rt);
	renderer->gl.glBindTexture(GL_TEXTURE_2D, texture);
	GLint prev_min_filter = GL_NEAREST, prev_mag_filter = GL_NEAREST;
	GLint prev_base_level = 0, prev_max_level = 1000;
	renderer->gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &prev_min_filter);
	renderer->gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, &prev_mag_filter);
	renderer->gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, &prev_base_level);
	renderer->gl.glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &prev_max_level);
	renderer->gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	renderer->gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	int ok = temp_rt != 0;
	for (uint32_t i = 0; ok && i < level_count; ++i) {
		GLsizei w = levels[i]->width;
		GLsizei h = levels[i]->height;
		size_t px = 0, bytes = 0;
		if (multiply_size((size_t)w, (size_t)h, &px) != 0 ||
		    multiply_size(px, 4u, &bytes) != 0 ||
		    bytes > KIKI_GL_MAX_SUBMISSION_BYTES) {
			ok = 0;
			break;
		}
		rgba_levels[i] = (uint8_t *)malloc(bytes);
		if (!rgba_levels[i]) {
			ok = 0;
			break;
		}
		renderer->gl.glBindTexture(GL_TEXTURE_2D, temp_rt);
		renderer->gl.glTexImage2D(
			GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0,
			GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		renderer->gl.glBindFramebuffer(
			GL_FRAMEBUFFER, renderer->scratch_framebuffer);
		renderer->gl.glFramebufferTexture2D(
			GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
			GL_TEXTURE_2D, temp_rt, 0);
		renderer->gl.glViewport(0, 0, w, h);
		renderer->gl.glBindTexture(GL_TEXTURE_2D, texture);
		renderer->gl.glTexParameteri(
			GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, levels[i]->level);
		renderer->gl.glTexParameteri(
			GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels[i]->level);
		renderer->gl.glUseProgram(renderer->bc_demote_program);
		if (renderer->bc_demote_tex_location >= 0)
			renderer->gl.glUniform1i(renderer->bc_demote_tex_location, 0);
		if (renderer->bc_demote_lod_location >= 0)
			renderer->gl.glUniform1i(renderer->bc_demote_lod_location, 0);
		renderer->gl.glBindVertexArray(renderer->bc_demote_vao);
		renderer->gl.glDrawArrays(GL_TRIANGLES, 0, 3);
		renderer->gl.glReadPixels(
			0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba_levels[i]);
	}
	renderer->gl.glBindTexture(GL_TEXTURE_2D, texture);
	renderer->gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, prev_min_filter);
	renderer->gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, prev_mag_filter);
	renderer->gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, prev_base_level);
	renderer->gl.glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, prev_max_level);
	if (temp_rt) {
		renderer->gl.glBindFramebuffer(
			GL_FRAMEBUFFER, renderer->scratch_framebuffer);
		renderer->gl.glFramebufferTexture2D(
			GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
		renderer->gl.glDeleteTextures(1, &temp_rt);
	}
	if (ok) {
		renderer->gl.glBindTexture(GL_TEXTURE_2D, texture);
		for (uint32_t i = 0; i < level_count; ++i) {
			upload_tight_rgba_level(
				renderer, target, levels[i]->level, GL_RGBA,
				levels[i]->width, levels[i]->height, 0, rgba_levels[i]);
			levels[i]->internal_format = GL_RGBA;
			levels[i]->format = GL_RGBA;
			levels[i]->type = GL_UNSIGNED_BYTE;
			levels[i]->compressed_native = 0;
		}
	}
	for (uint32_t i = 0; i < level_count; ++i)
		free(rgba_levels[i]);

	/* Restore all saved GL state and discard any internal helper error. */
	renderer->gl.glBindTexture(GL_TEXTURE_2D, (GLuint)prev_tex0);
	renderer->gl.glActiveTexture((GLenum)prev_active_tex);
	renderer->gl.glBindVertexArray((GLuint)prev_vao);
	renderer->gl.glUseProgram((GLuint)prev_program);
	renderer->gl.glViewport(
		prev_viewport[0], prev_viewport[1],
		prev_viewport[2], prev_viewport[3]);
	renderer->gl.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)prev_draw_fbo);
	renderer->gl.glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)prev_read_fbo);
	renderer->gl.glColorMask(
		prev_color_mask[0], prev_color_mask[1],
		prev_color_mask[2], prev_color_mask[3]);
	if (prev_scissor) renderer->gl.glEnable(GL_SCISSOR_TEST);
	if (prev_blend) renderer->gl.glEnable(GL_BLEND);
	if (prev_depth) renderer->gl.glEnable(GL_DEPTH_TEST);
	if (prev_stencil) renderer->gl.glEnable(GL_STENCIL_TEST);
	if (prev_cull) renderer->gl.glEnable(GL_CULL_FACE);
	if (prev_discard) renderer->gl.glEnable(GL_RASTERIZER_DISCARD);
	renderer->gl.glPixelStorei(GL_PACK_ALIGNMENT, prev_pack_align);
	renderer->gl.glPixelStorei(GL_PACK_ROW_LENGTH, prev_pack_row);
	renderer->gl.glPixelStorei(GL_PACK_SKIP_ROWS, prev_pack_skip_rows);
	renderer->gl.glPixelStorei(GL_PACK_SKIP_PIXELS, prev_pack_skip_pixels);
	if (prev_pack_buf)
		renderer->gl.glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)prev_pack_buf);
	while (renderer->gl.glGetError() != 0) {}
	return ok ? 0 : -1;
}

static int upload_video_texture(
	kiki_gl_renderer_t *renderer,
	const struct gl_payload_tex_image_2d_video_stream *request,
	kiki_video_frame_view_t *retained_view)
{
	if (!request || request->target != GL_TEXTURE_2D ||
	    request->requested_width <= 0 || request->requested_height <= 0 ||
	    (uint32_t)request->requested_width > 4096u ||
	    (uint32_t)request->requested_height > 2160u ||
	    renderer->active_texture_unit >= KIKI_GL_TEXTURE_UNIT_CAPACITY)
		return 0;
	GLuint texture = renderer->bound_textures[renderer->active_texture_unit];
	kiki_gl_video_texture_t *state = video_texture_state(
		renderer, texture, texture != 0);
	if (!state)
		return 0;
#if defined(__linux__) || defined(__APPLE__)
	if (renderer->pending_video_blit_count > 0u)
		reap_pending_video_blits(renderer, 0);
#endif
	kiki_video_frame_view_t view;
	memset(&view, 0, sizeof(view));
	kiki_video_status_t result;
	if (retained_view) {
		if (retained_view->_slot) {
			/* Ownership of the submit-time pin moves into this command. */
			view = *retained_view;
			memset(retained_view, 0, sizeof(*retained_view));
			result = KIKI_VIDEO_STATUS_OK;
		} else {
			/* The submit-time lookup already failed. Retrying after the guest
			 * write returns can race eglDestroyImageKHR and accidentally bind
			 * a different/latest frame; preserve the existing texture. */
			result = KIKI_VIDEO_STATUS_NOT_FOUND;
		}
	} else {
		result = lock_video_request(renderer, request, &view);
	}
	renderer_trace_video_request(
		renderer, state, texture, request, result, &view);
	if (result == KIKI_VIDEO_STATUS_OK) {
#if defined(__linux__)
		if (view.frame_kind == KIKI_VIDEO_FRAME_DMABUF_NV12) {
			uint32_t failed_stream_cookie = 0;
			GLsync deferred_fence = NULL;
			EGLImageKHR deferred_image = EGL_NO_IMAGE_KHR;
			const kiki_video_dmabuf_frame_t *frame =
				(const kiki_video_dmabuf_frame_t *)view.native_handle;
			int valid = frame && view.width == frame->width &&
				view.height == frame->height &&
				renderer->dmabuf_video_available;
			if (valid &&
				(!state->decoded || state->last_sequence != view.sequence)) {
				valid = convert_dmabuf_video_frame(renderer, frame, state,
					(uint32_t)request->requested_width,
					(uint32_t)request->requested_height,
					&deferred_fence, &deferred_image) == 0;
				if (valid) {
					forget_texture_storage(renderer, state->texture);
					atomic_fetch_add_explicit(&renderer->video_uploads, 1,
						memory_order_relaxed);
				} else {
					failed_stream_cookie = view.stream_cookie;
				}
			}
			if (valid) {
				state->decoded = 1;
				state->native_copy = 1;
				state->last_sequence = view.sequence;
			}
			if (deferred_fence) {
				enqueue_pending_video_blit(renderer, deferred_fence,
					deferred_image, &view);
			} else {
				kiki_video_manager_unlock_frame(
					renderer->config.video_manager, &view);
			}
			if (failed_stream_cookie) {
				kiki_video_manager_report_native_frame_failure(
					renderer->config.video_manager, failed_stream_cookie);
			}
			if (valid) {
				return 0;
			}
			atomic_fetch_add_explicit(
				&renderer->video_misses, 1, memory_order_relaxed);
			return 0;
		}
#endif
		if (view.frame_kind == KIKI_VIDEO_FRAME_D3D11_BGRA8) {
			uint32_t failed_stream_cookie = 0;
			uint32_t req_w = (uint32_t)request->requested_width;
			uint32_t req_h = (uint32_t)request->requested_height;
			int valid = view.native_handle && view.width && view.height &&
				view.width <= 4096u && view.height <= 2304u &&
				renderer->egl.eglCreateImageKHR &&
				renderer->egl.eglDestroyImageKHR &&
				renderer->gl.glEGLImageTargetTexture2DOES;
			if (valid &&
				(!state->decoded || state->last_sequence != view.sequence ||
				 state->storage_width != req_w ||
				 state->storage_height != req_h)) {
				const EGLint attributes[] = { EGL_NONE };
				void *image_handle = view.native_handle;
				uint64_t image_surface_id = view.native_surface_id;
				void *image_owner = view.native_owner;
				void (*image_retain)(void *) = view.retain_native;
				void (*image_release)(void *) = view.release_native;
				int resized = state->storage_width != req_w ||
					state->storage_height != req_h;
#if defined(_WIN32)
				kiki_video_d3d11_surface_t *fitted_surface = NULL;
				if (view.width != req_w || view.height != req_h) {
					if (!renderer->native_video_device) {
						valid = 0;
					} else {
						if (!renderer->video_fitter &&
							kiki_video_d3d11_fitter_create(
								renderer->native_video_device,
								&renderer->video_fitter) < 0) {
							valid = 0;
						}
						if (valid && kiki_video_d3d11_fitter_fit_bgra_pooled(
							renderer->video_fitter,
							view.native_handle, view.native_surface_id,
							view.width, view.height,
							req_w, req_h, &fitted_surface) < 0) {
							valid = 0;
						} else if (valid) {
							image_handle =
								kiki_video_d3d11_surface_texture(fitted_surface);
							image_surface_id =
								kiki_video_d3d11_surface_id(fitted_surface);
							image_owner = fitted_surface;
							image_retain = kiki_video_d3d11_surface_retain;
							image_release = kiki_video_d3d11_surface_release;
						}
					}
				}
#endif
				EGLImageKHR image = EGL_NO_IMAGE_KHR;
				int cache_hit = 0;
				if (valid && !resized && image_surface_id != 0u) {
					for (uint32_t i = 0u; i < KIKI_GL_EGL_IMAGE_CACHE_CAPACITY; ++i) {
						kiki_gl_egl_image_cache_entry_t *e =
							&state->egl_image_cache[i];
						if (e->image != EGL_NO_IMAGE_KHR &&
							e->surface_id == image_surface_id &&
							e->native_handle == image_handle) {
							image = e->image;
							e->last_used = ++state->egl_image_cache_clock;
							cache_hit = 1;
							break;
						}
					}
				}
				if (valid && image == EGL_NO_IMAGE_KHR) {
					image = renderer->egl.eglCreateImageKHR(
						renderer->display, EGL_NO_CONTEXT,
						EGL_D3D11_TEXTURE_ANGLE, image_handle,
						attributes);
				}
				GLenum bind_error = 0;
				if (valid && image != EGL_NO_IMAGE_KHR) {
					save_pending_guest_errors(renderer);
					renderer->gl.glEGLImageTargetTexture2DOES(
						request->target, image);
					bind_error = drain_internal_gl_errors(renderer);
				}
				if (valid && image != EGL_NO_IMAGE_KHR && bind_error == 0) {
					forget_texture_storage(renderer, state->texture);
					if (resized)
						release_native_video_image_cache(renderer, state);
					if (image_surface_id != 0u) {
						if (state->native_image != EGL_NO_IMAGE_KHR) {
							(void)renderer->egl.eglDestroyImageKHR(
								renderer->display, state->native_image);
							state->native_image = EGL_NO_IMAGE_KHR;
						}
						if (!cache_hit) {
							uint32_t victim = 0u;
							uint64_t oldest_used = UINT64_MAX;
							for (uint32_t i = 0u; i < KIKI_GL_EGL_IMAGE_CACHE_CAPACITY; ++i) {
								if (state->egl_image_cache[i].image == EGL_NO_IMAGE_KHR) {
									victim = i;
									break;
								}
								if (state->egl_image_cache[i].last_used < oldest_used) {
									oldest_used = state->egl_image_cache[i].last_used;
									victim = i;
								}
							}
							if (state->egl_image_cache[victim].image != EGL_NO_IMAGE_KHR) {
								(void)renderer->egl.eglDestroyImageKHR(
									renderer->display,
									state->egl_image_cache[victim].image);
							}
							state->egl_image_cache[victim].native_handle = image_handle;
							state->egl_image_cache[victim].surface_id = image_surface_id;
							state->egl_image_cache[victim].image = image;
							state->egl_image_cache[victim].last_used =
								++state->egl_image_cache_clock;
						}
					} else {
						release_native_video_image_cache(renderer, state);
						if (state->native_image != EGL_NO_IMAGE_KHR) {
							(void)renderer->egl.eglDestroyImageKHR(
								renderer->display, state->native_image);
						}
						state->native_image = image;
					}
					if (image_owner != state->bound_native_owner) {
						if (image_owner && image_retain)
							image_retain(image_owner);
						release_bound_native_surface(state);
						state->bound_native_owner = image_owner;
						state->release_bound_native = image_release;
					}
					state->bound_egl_image = image;
					state->native_egl_bound = 1;
					state->storage_width = req_w;
					state->storage_height = req_h;
					state->storage_internal_format = 0;
					atomic_fetch_add_explicit(
						&renderer->video_uploads, 1,
						memory_order_relaxed);
				} else {
					if (!cache_hit && image != EGL_NO_IMAGE_KHR) {
						(void)renderer->egl.eglDestroyImageKHR(
							renderer->display, image);
					}
					valid = 0;
					failed_stream_cookie = view.stream_cookie;
				}
#if defined(_WIN32)
				if (fitted_surface)
					kiki_video_d3d11_surface_release(fitted_surface);
#endif
			}
			if (valid) {
				state->decoded = 1;
				state->native_copy = 0;
				state->last_sequence = view.sequence;
			}
			kiki_video_manager_unlock_frame(
				renderer->config.video_manager, &view);
			if (failed_stream_cookie) {
				kiki_video_manager_report_native_frame_failure(
					renderer->config.video_manager, failed_stream_cookie);
			}
			if (valid)
				return 0;
			atomic_fetch_add_explicit(
				&renderer->video_misses, 1, memory_order_relaxed);
			return 0;
		}
#if defined(__APPLE__)
		if (view.frame_kind == KIKI_VIDEO_FRAME_IOSURFACE_BGRA8) {
			const kiki_video_iosurface_frame_t *native =
				(const kiki_video_iosurface_frame_t *)view.native_handle;
			uint32_t failed_stream_cookie = 0;
			GLsync deferred_fence = NULL;
			int valid = native && native->surface && view.width &&
				view.height && view.width <= 4096u && view.height <= 2304u &&
				renderer->iosurface_video_available;
			if (valid &&
				(!state->decoded || state->last_sequence != view.sequence)) {
				if (convert_iosurface_video_frame(renderer, native, state,
					(uint32_t)request->requested_width,
					(uint32_t)request->requested_height,
					&deferred_fence) == 0) {
					forget_texture_storage(renderer, state->texture);
					release_native_video_image(renderer, state);
					state->native_copy = 1;
					atomic_fetch_add_explicit(
						&renderer->video_uploads, 1, memory_order_relaxed);
				} else {
					valid = 0;
					failed_stream_cookie = view.stream_cookie;
				}
			}
			if (valid) {
				state->decoded = 1;
				state->last_sequence = view.sequence;
			}
			if (deferred_fence) {
				enqueue_pending_video_blit(renderer, deferred_fence,
					EGL_NO_IMAGE_KHR, &view);
			} else {
				kiki_video_manager_unlock_frame(
					renderer->config.video_manager, &view);
			}
			if (failed_stream_cookie) {
				kiki_video_manager_report_native_frame_failure(
					renderer->config.video_manager, failed_stream_cookie);
			}
			if (valid)
				return 0;
			atomic_fetch_add_explicit(
				&renderer->video_misses, 1, memory_order_relaxed);
			return 0;
		}
#endif
		size_t row_bytes = 0;
		size_t tail_offset = 0;
		int valid = view.rgba && view.width && view.height &&
			view.width <= 4096u && view.height <= 2160u &&
			multiply_size(view.width, 4u, &row_bytes) == 0 &&
			view.stride_bytes >= row_bytes &&
			(view.stride_bytes & 3u) == 0 &&
			(size_t)(view.stride_bytes / 4u) <= (size_t)INT32_MAX &&
			multiply_size(view.stride_bytes, view.height - 1u, &tail_offset) == 0 &&
			tail_offset <= SIZE_MAX - row_bytes &&
			view.rgba_bytes >= tail_offset + row_bytes;
		if (valid) {
			if (!state->decoded || state->last_sequence != view.sequence) {
				const uint8_t *upload_rgba = view.rgba;
				GLint upload_row_length = 0;
				if (view.width == (uint32_t)request->requested_width &&
					view.height == (uint32_t)request->requested_height) {
					/* Upload directly from view.rgba using GL_UNPACK_ROW_LENGTH
					 * when the decoder produced a stride-padded RGBA surface. */
					if (view.stride_bytes != row_bytes)
						upload_row_length = (GLint)(view.stride_bytes / 4u);
				} else if (view.width <
					(uint32_t)request->requested_width &&
					view.height == (uint32_t)request->requested_height) {
					if (pad_strided_rgba(renderer, view.rgba, view.width,
						view.height, view.stride_bytes,
						(uint32_t)request->requested_width,
						(uint32_t)request->requested_height,
						&upload_rgba) != 0) {
						valid = 0;
					}
				} else {
					if (scale_strided_rgba(renderer, view.rgba, view.width,
						view.height, view.stride_bytes,
						(uint32_t)request->requested_width,
						(uint32_t)request->requested_height,
						&upload_rgba) != 0) {
						valid = 0;
					}
				}
				if (!valid)
					goto software_done;
				save_pending_guest_errors(renderer);
				int can_subimage = !state->native_image && !state->native_egl_bound &&
					!state->native_copy &&
					state->storage_width == (uint32_t)request->requested_width &&
					state->storage_height == (uint32_t)request->requested_height &&
					state->storage_internal_format == request->internal_format;
				if (can_subimage) {
					update_strided_rgba(
						renderer, request->target, 0, 0, 0,
						request->requested_width,
						request->requested_height, upload_row_length,
						upload_rgba);
					GLenum upload_error = take_internal_gl_error(renderer);
					if (upload_error != 0) {
						state->storage_width = 0;
						state->storage_height = 0;
						state->storage_internal_format = 0;
						valid = 0;
						goto software_done;
					}
					atomic_fetch_add_explicit(
						&renderer->video_subimage_uploads, 1,
						memory_order_relaxed);
				} else {
					upload_strided_rgba_level(
						renderer, request->target, 0,
						request->internal_format,
						request->requested_width,
						request->requested_height, 0, upload_row_length,
						upload_rgba);
					GLenum upload_error = take_internal_gl_error(renderer);
					if (upload_error != 0) {
						state->storage_width = 0;
						state->storage_height = 0;
						state->storage_internal_format = 0;
						valid = 0;
						goto software_done;
					}
					kiki_gl_texture_storage_t *level0 =
						texture_storage_entry(
							renderer, request->target, 0,
							state->texture, 0);
					if (level0) {
						level0->width = request->requested_width;
						level0->height = request->requested_height;
						level0->internal_format = request->internal_format;
						level0->format = GL_RGBA;
						level0->type = GL_UNSIGNED_BYTE;
						level0->undefined = 0;
						level0->immutable = 0;
						level0->compressed_native = 0;
					}
					state->storage_width =
						(uint32_t)request->requested_width;
					state->storage_height =
						(uint32_t)request->requested_height;
					state->storage_internal_format =
						request->internal_format;
				}
				atomic_fetch_add_explicit(
					&renderer->video_uploads, 1, memory_order_relaxed);
				release_native_video_image(renderer, state);
			}
			state->decoded = 1;
			state->native_copy = 0;
			state->last_sequence = view.sequence;
		}
	software_done:
		kiki_video_manager_unlock_frame(
			renderer->config.video_manager, &view);
		if (valid)
			return 0;
	}
	atomic_fetch_add_explicit(
		&renderer->video_misses, 1, memory_order_relaxed);
	/* Keep the guest's existing texture contents until a decoded frame arrives.
	 * Replacing an initial miss with an opaque black allocation makes transient
	 * video surfaces cover the scene while the decoder catches up. */
	return 0;
}

/* At draw time the software rasterizer (llvmpipe) fetches each enabled vertex
 * attribute directly from its source memory. Two guest patterns leave that
 * source pointing at an unmapped address, so the fetch reads from a near-null
 * address and crashes inside libgallium (observed: memcpy from src ~0x8 during
 * glDrawArrays). Conformant hardware treats both defensively; the software path
 * dereferences the bad pointer.
 *
 *  1. Empty VBO: the guest orphans a streaming buffer with glBufferData(size 0)
 *     but leaves a stale enabled attribute pointing at the now-empty buffer
 *     (GL_BUFFER_SIZE == 0, storage NULL) while drawing other geometry. We give
 *     the buffer just enough zero-filled storage to cover the draw so the fetch
 *     reads zeros and the draw's other, backed attributes still render.
 *
 *  2. Client-side array: on the default VAO the guest re-specifies an attribute
 *     with glVertexAttribPointer while no VBO is bound, so the (guest-space)
 *     pointer is used verbatim as a host address. We cannot fetch guest memory
 *     here, so we disable the attribute for the draw — llvmpipe then supplies
 *     the constant default, matching a driver that returns zeros for an
 *     unfetchable array. The returned bitmask tells the caller which attributes
 *     to re-enable after the draw so persistent VAO state is preserved.
 *
 * `max_vertices` is one past the highest vertex index the draw will read. Set
 * KIKI_GL_DRAW_GUARD_LOG to report repairs. */
static int buffer_target_slot(GLenum target, int context_es31)
{
	switch (target) {
	case 0x8892u: return 0;  /* GL_ARRAY_BUFFER */
	case 0x8893u: return 1;  /* GL_ELEMENT_ARRAY_BUFFER (VAO-owned) */
	case 0x88EBu: return 2;  /* GL_PIXEL_PACK_BUFFER */
	case 0x88ECu: return 3;  /* GL_PIXEL_UNPACK_BUFFER */
	case 0x8A11u: return 4;  /* GL_UNIFORM_BUFFER */
	case 0x8C8Eu: return 5;  /* GL_TRANSFORM_FEEDBACK_BUFFER */
	case 0x8F36u: return 6;  /* GL_COPY_READ_BUFFER */
	case 0x8F37u: return 7;  /* GL_COPY_WRITE_BUFFER */
	case 0x90D2u: return context_es31 ? 8 : -1;  /* GL_SHADER_STORAGE_BUFFER (ES 3.1) */
	case 0x92C0u: return context_es31 ? 9 : -1;  /* GL_ATOMIC_COUNTER_BUFFER (ES 3.1) */
	case 0x90EEu: return context_es31 ? 10 : -1; /* GL_DISPATCH_INDIRECT_BUFFER (ES 3.1) */
	case 0x8F3Fu: return context_es31 ? 11 : -1; /* GL_DRAW_INDIRECT_BUFFER (ES 3.1) */
	default: return -1;
	}
}

static void clear_all_vbo_backed_flags(kiki_gl_renderer_t *renderer)
{
	if (!renderer->vbo_shadow)
		return;
	for (uint32_t i = 0; i < KIKI_GL_VBO_SHADOW_CAPACITY; i++)
		renderer->vbo_shadow[i].backed = 0;
}

static int valid_vertex_attrib_format(GLint size, GLenum type, int integer_form)
{
	if (size < 1 || size > 4)
		return 0;
	switch (type) {
	case 0x1400u: /* GL_BYTE */
	case 0x1401u: /* GL_UNSIGNED_BYTE */
	case 0x1402u: /* GL_SHORT */
	case 0x1403u: /* GL_UNSIGNED_SHORT */
	case 0x1404u: /* GL_INT */
	case 0x1405u: /* GL_UNSIGNED_INT */
		return 1;
	case 0x1406u: /* GL_FLOAT */
	case 0x140Bu: /* GL_HALF_FLOAT */
	case 0x140Cu: /* GL_FIXED */
		return !integer_form;
	case 0x8D9Fu: /* GL_INT_2_10_10_10_REV */
	case 0x8368u: /* GL_UNSIGNED_INT_2_10_10_10_REV */
		return !integer_form && size == 4;
	default:
		return 0;
	}
}

static void record_vertex_attrib_pointer_shadow(
	kiki_gl_renderer_t *renderer, uint32_t index, GLint size, GLenum type,
	GLint stride, uint64_t offset, int integer_form)
{
	if (!renderer->current_vao_tracked || !renderer->vao_shadow ||
	    !renderer->vbo_shadow ||
	    renderer->current_vao >= KIKI_GL_VAO_SHADOW_CAPACITY ||
	    index >= (uint32_t)renderer->max_vertex_attribs)
		return;
	kiki_gl_vao_shadow_t *vao = &renderer->vao_shadow[renderer->current_vao];
	uint32_t bit = (uint32_t)1u << index;
	int rejected_named_client =
		renderer->current_vao != 0u &&
		renderer->array_buffer == 0u &&
		offset != 0u;
	int tracked_buf =
		renderer->array_buffer == 0u ||
		renderer->array_buffer < KIKI_GL_VBO_SHADOW_CAPACITY;
	if (!rejected_named_client && tracked_buf &&
	    stride >= 0 && stride <= KIKI_GL_SAFE_MAX_ATTRIB_STRIDE &&
	    valid_vertex_attrib_format(size, type, integer_form)) {
		vao->uncertain_mask &= ~bit;
		if (renderer->array_buffer != 0u) {
			GLuint buf = renderer->array_buffer;
			if (renderer->vbo_shadow[buf].generation == 0u)
				renderer->vbo_shadow[buf].generation =
					++renderer->vbo_next_generation;
			vao->vbo_backed_mask |= bit;
			vao->attrib_vbo[index] = buf;
			vao->attrib_vbo_gen[index] =
				renderer->vbo_shadow[buf].generation;
		} else {
			vao->vbo_backed_mask &= ~bit;
			vao->attrib_vbo[index] = 0u;
			vao->attrib_vbo_gen[index] = 0u;
		}
	} else {
		/* Uncertain or potentially rejected pointer call: preserve
		 * fail-closed exact GL inspection on subsequent draws. */
		vao->uncertain_mask |= bit;
	}
}

static int vao_shadow_proves_draw_safe(const kiki_gl_renderer_t *renderer)
{
	if (renderer->draw_guard_always || !renderer->current_vao_tracked ||
	    !renderer->vao_shadow || !renderer->vbo_shadow ||
	    renderer->current_vao >= KIKI_GL_VAO_SHADOW_CAPACITY)
		return 0;
	const kiki_gl_vao_shadow_t *vao = &renderer->vao_shadow[renderer->current_vao];
	uint32_t enabled = vao->enabled_mask;
	if (enabled == 0u)
		return 1;
	if ((enabled & vao->uncertain_mask) != 0u ||
	    (enabled & ~vao->vbo_backed_mask) != 0u)
		return 0;
	GLint max_attribs = renderer->max_vertex_attribs;
	if (max_attribs <= 0 || max_attribs > (GLint)KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS)
		max_attribs = 16;
	for (GLint index = 0; index < max_attribs && enabled; index++) {
		uint32_t bit = (uint32_t)1u << index;
		if (!(enabled & bit))
			continue;
		enabled &= ~bit;
		GLuint vbo = vao->attrib_vbo[index];
		if (vbo == 0u || vbo >= KIKI_GL_VBO_SHADOW_CAPACITY)
			return 0;
		const kiki_gl_vbo_shadow_t *buf = &renderer->vbo_shadow[vbo];
		if (buf->generation == 0u ||
		    buf->generation != vao->attrib_vbo_gen[index] ||
		    !buf->backed)
			return 0;
	}
	return 1;
}

static uint32_t make_draw_vertex_arrays_safe(
	kiki_gl_renderer_t *renderer, uint64_t max_vertices)
{
	if (max_vertices == 0)
		return 0;

	/* Fast path for both hardware (ANGLE/D3D11, GPU GL) and software
	 * (llvmpipe): VAO + VBO shadow tracking proves every enabled attribute
	 * on the current VAO is bound to a live, non-empty VBO (size > 0). */
	if (vao_shadow_proves_draw_safe(renderer))
		return 0;

	void (*get_attrib_iv)(GLuint, GLenum, GLint *) =
		renderer->gl.glGetVertexAttribiv;
	void (*get_attrib_ptr)(GLuint, GLenum, void **) =
		renderer->gl.glGetVertexAttribPointerv;
	void (*get_buffer_param_iv)(GLenum, GLenum, GLint *) =
		renderer->gl.glGetBufferParameteriv;
	if (!get_attrib_iv || !get_attrib_ptr || !get_buffer_param_iv ||
	    !renderer->gl.glGetIntegerv || !renderer->gl.glBindBuffer ||
	    !renderer->gl.glBufferData || !renderer->gl.glDisableVertexAttribArray)
		return 0;

	GLint max_attribs = renderer->max_vertex_attribs;
	if (max_attribs <= 0 || max_attribs > (GLint)KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS)
		max_attribs = 16;

	/* GL_ARRAY_BUFFER binding is context (not VAO) state, so save/restore it
	 * around the per-buffer queries and any repair upload. */
	GLint saved_array_buffer = 0;
	renderer->gl.glGetIntegerv(
		0x8894 /*GL_ARRAY_BUFFER_BINDING*/, &saved_array_buffer);

	int log = renderer->draw_guard_log;
	uint32_t disabled_mask = 0;
	int bound_changed = 0;
	for (GLint index = 0; index < max_attribs; index++) {
		GLint enabled = 0;
		get_attrib_iv((GLuint)index,
			0x8622 /*GL_VERTEX_ATTRIB_ARRAY_ENABLED*/, &enabled);
		if (!enabled)
			continue;
		GLint buffer = 0;
		get_attrib_iv((GLuint)index,
			0x889F /*GL_VERTEX_ATTRIB_ARRAY_BUFFER_BINDING*/, &buffer);
		if (buffer == 0) {   /* client-side array: unfetchable guest pointer */
			renderer->gl.glDisableVertexAttribArray((GLuint)index);
			disabled_mask |= (uint32_t)1u << index;
			if (log)
				kiki_run_log_fprintf(stderr, "gl_daemon.log", "[draw-guard] disabled client-array attrib %d "
					"(no VBO bound)\n", (int)index);
			continue;
		}
		renderer->gl.glBindBuffer(0x8892 /*GL_ARRAY_BUFFER*/, (GLuint)buffer);
		bound_changed = 1;
		GLint size = 0;
		get_buffer_param_iv(0x8892, 0x8764 /*GL_BUFFER_SIZE*/, &size);
		if (size > 0)
			continue;      /* already backed */

		/* Byte extent this draw will read from the attribute:
		 *   offset + stride*(max_vertices-1) + element_size. */
		GLint comps = 4, type = 0x1406 /*FLOAT*/, stride = 0;
		void *off_ptr = NULL;
		get_attrib_iv((GLuint)index, 0x8623 /*ARRAY_SIZE*/, &comps);
		get_attrib_iv((GLuint)index, 0x8625 /*ARRAY_TYPE*/, &type);
		get_attrib_iv((GLuint)index, 0x8624 /*ARRAY_STRIDE*/, &stride);
		get_attrib_ptr((GLuint)index, 0x8645 /*ARRAY_POINTER*/, &off_ptr);
		uint64_t type_bytes;
		switch (type) {
		case 0x1400: case 0x1401: type_bytes = 1; break; /* (U)BYTE */
		case 0x1402: case 0x1403: case 0x140B:           /* (U)SHORT, HALF */
			type_bytes = 2; break;
		default: type_bytes = 4; break;                  /* (U)INT/FLOAT/... */
		}
		uint64_t element = (type == 0x8D9F || type == 0x8368) /* packed 10_10_10_2 */
			? 4u : (uint64_t)(comps > 0 ? comps : 4) * type_bytes;
		uint64_t step = stride > 0 ? (uint64_t)stride : element;
		uint64_t needed = (uint64_t)(uintptr_t)off_ptr +
			step * (max_vertices - 1) + element;
		if (needed < 4096u)                 /* small floor; avoids re-alloc churn */
			needed = 4096u;
		if (needed > 64u * 1024u * 1024u)   /* never balloon on a bad count */
			needed = 64u * 1024u * 1024u;

		if (needed > renderer->draw_guard_zeros_cap) {
			uint8_t *grown = (uint8_t *)realloc(renderer->draw_guard_zeros, needed);
			if (!grown)
				continue;
			memset(grown, 0, needed);
			renderer->draw_guard_zeros = grown;
			renderer->draw_guard_zeros_cap = needed;
		}
		renderer->gl.glBufferData(0x8892, (GLsizeiptr)needed, renderer->draw_guard_zeros,
			0x88E0 /*GL_STREAM_DRAW*/);
		GLint repaired_size = 0;
		get_buffer_param_iv(0x8892, 0x8764 /*GL_BUFFER_SIZE*/, &repaired_size);
		if (renderer->vbo_shadow && (GLuint)buffer < KIKI_GL_VBO_SHADOW_CAPACITY &&
		    renderer->vbo_shadow[(GLuint)buffer].generation != 0u)
			renderer->vbo_shadow[(GLuint)buffer].backed =
				repaired_size > 0 ? 1u : 0u;
		if (log)
			kiki_run_log_fprintf(stderr, "gl_daemon.log", "[draw-guard] backed empty VBO name=%d attrib=%d "
				"with %llu zero bytes (draw reads %llu verts)\n",
				(int)buffer, (int)index, (unsigned long long)needed,
				(unsigned long long)max_vertices);
	}
	if (bound_changed)
		renderer->gl.glBindBuffer(0x8892, (GLuint)saved_array_buffer);
	return disabled_mask;
}

/* Re-enable the attributes make_draw_vertex_arrays_safe() disabled, so the
 * guest's persistent VAO enable state survives the draw untouched. */
static void restore_disabled_vertex_arrays(
	kiki_gl_renderer_t *renderer, uint32_t disabled_mask)
{
	if (!disabled_mask || !renderer->gl.glEnableVertexAttribArray)
		return;
	for (int index = 0; index < 32; index++)
		if (disabled_mask & ((uint32_t)1u << index))
			renderer->gl.glEnableVertexAttribArray((GLuint)index);
}

#define COPY_PAYLOAD(type, name) \
	type name; \
	if (copy_payload(&(name), sizeof(name), payload, payload_bytes) != 0) \
		return synchronous ? reply_error(job, "short graphics payload") : -1
#define REQUIRE_BYTES(count) do { \
	if ((count) > payload_bytes) \
		return synchronous ? reply_error(job, "short graphics payload") : -1; \
} while (0)
#define REPLY_OK_IF_SYNC() \
	return synchronous ? reply_ok(job) : 0

static int execute_command(
	kiki_gl_renderer_t *renderer, kiki_gl_job_t *job,
	uint16_t op, uint16_t flags,
	const uint8_t *payload, size_t payload_bytes)
{
	int synchronous = (flags & GL_FLAG_SYNC) != 0;
	switch (op) {
	case GL_OP_PING:
		REPLY_OK_IF_SYNC();
	case GL_OP_GL_VIEWPORT: {
		COPY_PAYLOAD(struct gl_payload_viewport, value);
		renderer->gl.glViewport(value.x, value.y, value.w, value.h);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CLEAR_COLOR: {
		COPY_PAYLOAD(struct gl_payload_clear_color, value);
		renderer->gl.glClearColor(value.r, value.g, value.b, value.a);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CLEAR: {
		COPY_PAYLOAD(struct gl_payload_clear, value);
		renderer->gl.glClear(value.mask);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_GET_ERROR: {
		GLenum error = 0;
		if (renderer->pending_guest_error_count > 0) {
			error = renderer->pending_guest_errors[
				renderer->pending_guest_error_head];
			renderer->pending_guest_error_head =
				(renderer->pending_guest_error_head + 1u) & 15u;
			renderer->pending_guest_error_count--;
		} else {
			error = renderer->gl.glGetError();
		}
		return synchronous ? reply_value(job, error) : 0;
	}
	case GL_OP_GL_FINISH:
		renderer->gl.glFinish();
		REPLY_OK_IF_SYNC();
	case GL_OP_GL_FLUSH:
		renderer->gl.glFlush();
		REPLY_OK_IF_SYNC();
	case GL_OP_GL_READ_PIXELS: {
		COPY_PAYLOAD(struct gl_payload_read_pixels, value);
		return synchronous ? reply_pixels(renderer, job, &value) : -1;
	}
	case GL_OP_GL_PRESENT: {
#if defined(__linux__) || defined(__APPLE__)
		if (renderer->pending_video_blit_count > 0u)
			reap_pending_video_blits(renderer, 0);
#endif
		COPY_PAYLOAD(struct gl_payload_present, value);
		uint64_t submitted_sequence = 0;
		if (!job->page_flip_fallback &&
		    job->executed_present_count < job->submitted_present_count)
			submitted_sequence =
				job->first_submitted_present +
				job->executed_present_count;
		job->executed_present_count++;
		int capture_result = capture_present(
			renderer, &value, submitted_sequence, 0, job->capture_epoch);
		if (capture_result <= 0)
			record_submitted_present_result(
				renderer, submitted_sequence, capture_result == 0);
		if (capture_result < 0)
			return synchronous ? reply_error(job, "frame capture failed") : -1;
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_GEN_BUFFERS:
	case GL_OP_GL_GEN_VERTEX_ARRAYS:
	case GL_OP_GL_GEN_TEXTURES:
	case GL_OP_GL_GEN_FRAMEBUFFERS:
	case GL_OP_GL_GEN_RENDERBUFFERS: {
		COPY_PAYLOAD(struct gl_payload_count, value);
		if (value.count > 65536u)
			return reply_error(job, "unbounded graphics id request");
		GLuint *ids = value.count
			? (GLuint *)calloc(value.count, sizeof(*ids)) : NULL;
		if (value.count && !ids)
			return reply_error(job, "graphics id allocation failed");
		if (op == GL_OP_GL_GEN_BUFFERS) {
			renderer->gl.glGenBuffers((GLsizei)value.count, ids);
			if (renderer->vbo_shadow) {
				for (uint32_t index = 0; index < value.count; index++) {
					GLuint id = ids[index];
					if (id != 0 && id < KIKI_GL_VBO_SHADOW_CAPACITY) {
						renderer->vbo_shadow[id].generation =
							++renderer->vbo_next_generation;
						renderer->vbo_shadow[id].backed = 0;
					}
				}
			}
		}
		else if (op == GL_OP_GL_GEN_VERTEX_ARRAYS) {
			renderer->gl.glGenVertexArrays((GLsizei)value.count, ids);
			if (renderer->vao_shadow) {
				for (uint32_t index = 0; index < value.count; index++) {
					GLuint id = ids[index];
					if (id != 0 && id < KIKI_GL_VAO_SHADOW_CAPACITY) {
						memset(&renderer->vao_shadow[id], 0,
							sizeof(renderer->vao_shadow[id]));
						renderer->vao_shadow[id].valid = 1;
					}
				}
			}
		}
		else if (op == GL_OP_GL_GEN_TEXTURES)
			renderer->gl.glGenTextures((GLsizei)value.count, ids);
		else if (op == GL_OP_GL_GEN_FRAMEBUFFERS)
			renderer->gl.glGenFramebuffers((GLsizei)value.count, ids);
		else
			renderer->gl.glGenRenderbuffers((GLsizei)value.count, ids);
		int result = reply_ids(job, ids, value.count);
		free(ids);
		return result;
	}
	case GL_OP_GL_DELETE_BUFFERS:
	case GL_OP_GL_DELETE_VERTEX_ARRAYS:
	case GL_OP_GL_DELETE_TEXTURES:
	case GL_OP_GL_DELETE_FRAMEBUFFERS:
	case GL_OP_GL_DELETE_RENDERBUFFERS: {
		COPY_PAYLOAD(struct gl_payload_count, value);
		size_t id_bytes = 0;
		if (multiply_size(value.count, sizeof(GLuint), &id_bytes) != 0)
			return -1;
		REQUIRE_BYTES(sizeof(value) + id_bytes);
		const GLuint *ids = (const GLuint *)(const void *)(payload + sizeof(value));
		if (op == GL_OP_GL_DELETE_BUFFERS) {
			kiki_gl_vao_shadow_t *bound_vao =
				(renderer->current_vao_tracked && renderer->vao_shadow &&
				 renderer->current_vao < KIKI_GL_VAO_SHADOW_CAPACITY)
					? &renderer->vao_shadow[renderer->current_vao] : NULL;
			for (uint32_t index = 0; index < value.count; index++) {
				GLuint id = ids[index];
				if (id == 0)
					continue;
				uint64_t deleted_gen =
					(renderer->vbo_shadow && id < KIKI_GL_VBO_SHADOW_CAPACITY)
						? renderer->vbo_shadow[id].generation : 0u;
				if (id == renderer->pixel_pack_buffer)
					renderer->pixel_pack_buffer = 0;
				if (id == renderer->pixel_unpack_buffer)
					renderer->pixel_unpack_buffer = 0;
				if (id == renderer->array_buffer)
					renderer->array_buffer = 0;
				for (uint32_t s = 0; s < KIKI_GL_BUFFER_TARGET_SLOTS; s++)
					if (renderer->buffer_bindings[s] == id)
						renderer->buffer_bindings[s] = 0;
				if (bound_vao) {
					if (bound_vao->ebo == id && deleted_gen != 0u &&
					    bound_vao->ebo_gen == deleted_gen) {
						bound_vao->ebo = 0;
						bound_vao->ebo_gen = 0;
					}
					uint32_t mask = bound_vao->vbo_backed_mask;
					for (uint32_t a = 0;
					     a < KIKI_GL_MAX_TRACKED_VERTEX_ATTRIBS && mask; a++) {
						uint32_t bit = (uint32_t)1u << a;
						if (!(mask & bit))
							continue;
						mask &= ~bit;
						/* Match exact object generation so deleting a reused
						 * numeric name cannot detach an older orphaned buffer
						 * still retained by this VAO. */
						if (bound_vao->attrib_vbo[a] == id &&
						    deleted_gen != 0u &&
						    bound_vao->attrib_vbo_gen[a] == deleted_gen) {
							bound_vao->attrib_vbo[a] = 0;
							bound_vao->attrib_vbo_gen[a] = 0;
							bound_vao->vbo_backed_mask &= ~bit;
						}
					}
				}
				if (renderer->vbo_shadow && id < KIKI_GL_VBO_SHADOW_CAPACITY) {
					renderer->vbo_shadow[id].backed = 0;
					renderer->vbo_shadow[id].generation =
						++renderer->vbo_next_generation;
				}
			}
			renderer->gl.glDeleteBuffers((GLsizei)value.count, ids);
		} else if (op == GL_OP_GL_DELETE_VERTEX_ARRAYS) {
			for (uint32_t index = 0; index < value.count; index++) {
				GLuint id = ids[index];
				if (id == 0)
					continue;
				if (renderer->vao_shadow && id < KIKI_GL_VAO_SHADOW_CAPACITY)
					memset(&renderer->vao_shadow[id], 0,
						sizeof(renderer->vao_shadow[id]));
				if (id == renderer->current_vao) {
					renderer->current_vao = 0;
					renderer->current_vao_tracked =
						renderer->vao_shadow != NULL &&
						renderer->vbo_shadow != NULL;
				}
			}
			renderer->gl.glDeleteVertexArrays((GLsizei)value.count, ids);
		}
		else if (op == GL_OP_GL_DELETE_TEXTURES) {
			renderer->gl.glDeleteTextures((GLsizei)value.count, ids);
			for (uint32_t index = 0; index < value.count; index++)
				forget_video_texture(renderer, ids[index]);
		} else if (op == GL_OP_GL_DELETE_FRAMEBUFFERS) {
			renderer->gl.glDeleteFramebuffers((GLsizei)value.count, ids);
			for (uint32_t index = 0; index < value.count; index++) {
				if (renderer->draw_framebuffer == ids[index])
					renderer->draw_framebuffer = 0;
				if (renderer->read_framebuffer == ids[index])
					renderer->read_framebuffer = 0;
				forget_fbo_attachments(renderer, ids[index]);
			}
		} else
			renderer->gl.glDeleteRenderbuffers((GLsizei)value.count, ids);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BIND_BUFFER:
	case GL_OP_GL_BIND_TEXTURE:
	case GL_OP_GL_BIND_FRAMEBUFFER:
	case GL_OP_GL_BIND_RENDERBUFFER: {
		COPY_PAYLOAD(struct gl_payload_bind, value);
		if (op == GL_OP_GL_BIND_BUFFER) {
			uint32_t k = renderer->bind_ring_head++ % 48u;
			renderer->bind_ring[k].kind =
				value.target == 0x8893u ? 2u : 3u;
			renderer->bind_ring[k].id = value.id;
			renderer->bind_ring[k].aux = value.target;
			renderer->gl.glBindBuffer(value.target, value.id);
		}
		else if (op == GL_OP_GL_BIND_TEXTURE) {
			renderer->gl.glBindTexture(value.target, value.id);
			if (value.target == GL_TEXTURE_2D &&
			    renderer->active_texture_unit < KIKI_GL_TEXTURE_UNIT_CAPACITY)
				renderer->bound_textures[renderer->active_texture_unit] = value.id;
		} else if (op == GL_OP_GL_BIND_FRAMEBUFFER) {
			renderer->gl.glBindFramebuffer(value.target, value.id);
			if (value.target == GL_FRAMEBUFFER ||
			    value.target == GL_DRAW_FRAMEBUFFER) {
				renderer->draw_framebuffer = value.id;
				if (value.id)
					renderer->last_scene_framebuffer = value.id;
			}
			if (value.target == GL_FRAMEBUFFER ||
			    value.target == GL_READ_FRAMEBUFFER)
				renderer->read_framebuffer = value.id;
		} else
			renderer->gl.glBindRenderbuffer(value.target, value.id);
		if (op == GL_OP_GL_BIND_BUFFER) {
			if (value.target == GL_PIXEL_PACK_BUFFER)
				renderer->pixel_pack_buffer = value.id;
			if (value.target == GL_PIXEL_UNPACK_BUFFER)
				renderer->pixel_unpack_buffer = value.id;
			if (value.target == 0x8892u /* GL_ARRAY_BUFFER */)
				renderer->array_buffer = value.id;
			int slot = buffer_target_slot(value.target, renderer->context_es31);
			if (slot >= 0) {
				if (value.id != 0 && renderer->vbo_shadow &&
				    value.id < KIKI_GL_VBO_SHADOW_CAPACITY &&
				    renderer->vbo_shadow[value.id].generation == 0u) {
					renderer->vbo_shadow[value.id].generation =
						++renderer->vbo_next_generation;
					renderer->vbo_shadow[value.id].backed = 0;
				}
				if (slot == 1 /* GL_ELEMENT_ARRAY_BUFFER */) {
					if (renderer->current_vao_tracked && renderer->vao_shadow &&
					    renderer->current_vao < KIKI_GL_VAO_SHADOW_CAPACITY) {
						kiki_gl_vao_shadow_t *vao =
							&renderer->vao_shadow[renderer->current_vao];
						vao->ebo = value.id;
						vao->ebo_gen =
							(value.id != 0 && renderer->vbo_shadow &&
							 value.id < KIKI_GL_VBO_SHADOW_CAPACITY)
								? renderer->vbo_shadow[value.id].generation : 0u;
					}
				} else {
					renderer->buffer_bindings[slot] = value.id;
					renderer->buffer_binding_uncertain[slot] = 0;
				}
			}
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BIND_VERTEX_ARRAY: {
		COPY_PAYLOAD(struct gl_payload_id_op, value);
		uint32_t k = renderer->bind_ring_head++ % 48u;
		renderer->bind_ring[k].kind = 1u;
		renderer->bind_ring[k].id = value.id;
		renderer->bind_ring[k].aux = 0u;
		renderer->gl.glBindVertexArray(value.id);
		if (renderer->vao_shadow && renderer->vbo_shadow &&
		    value.id < KIKI_GL_VAO_SHADOW_CAPACITY &&
		    renderer->vao_shadow[value.id].valid) {
			renderer->current_vao = value.id;
			renderer->current_vao_tracked = 1;
		} else {
			/* An ungenerated or high-ID VAO bind may fail in GLES and leave
			 * the prior VAO bound; fail closed for the remainder of the context
			 * so shadow state can never diverge from GL. */
			free(renderer->vao_shadow);
			renderer->vao_shadow = NULL;
			renderer->current_vao = value.id;
			renderer->current_vao_tracked = 0;
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BUFFER_DATA: {
		COPY_PAYLOAD(struct gl_payload_buffer_data, value);
		size_t data_bytes = payload_bytes - sizeof(value);
		if (data_bytes && data_bytes < value.size)
			return synchronous
				? reply_error(job, "short buffer allocation payload") : -1;
		renderer->gl.glBufferData(
			value.target, value.size,
			data_bytes ? payload + sizeof(value) : NULL, value.usage);
		if (renderer->vbo_shadow) {
			int slot = buffer_target_slot(value.target, renderer->context_es31);
			GLuint target_buf = 0;
			int target_known = 0;
			if (slot == 1 /* GL_ELEMENT_ARRAY_BUFFER */) {
				if (renderer->current_vao_tracked && renderer->vao_shadow &&
				    renderer->current_vao < KIKI_GL_VAO_SHADOW_CAPACITY) {
					const kiki_gl_vao_shadow_t *vao =
						&renderer->vao_shadow[renderer->current_vao];
					if (vao->ebo == 0u) {
						target_buf = 0u;
						target_known = 1;
					} else if (vao->ebo < KIKI_GL_VBO_SHADOW_CAPACITY &&
					           vao->ebo_gen != 0u &&
					           renderer->vbo_shadow[vao->ebo].generation == vao->ebo_gen) {
						target_buf = vao->ebo;
						target_known = 1;
					}
				}
			} else if (slot >= 0 && !renderer->buffer_binding_uncertain[slot]) {
				target_buf = renderer->buffer_bindings[slot];
				target_known = 1;
			}
			if (value.size == 0u) {
				if (target_known && target_buf != 0u &&
				    target_buf < KIKI_GL_VBO_SHADOW_CAPACITY)
					renderer->vbo_shadow[target_buf].backed = 0;
				else if (!target_known)
					clear_all_vbo_backed_flags(renderer);
			} else if (target_known && target_buf != 0u &&
			           target_buf < KIKI_GL_VBO_SHADOW_CAPACITY) {
				/* Confirm the driver actually allocated non-zero storage
				 * (without consuming any guest-visible GL error). */
				GLint actual_size = 0;
				if (renderer->gl.glGetBufferParameteriv)
					renderer->gl.glGetBufferParameteriv(
						value.target, 0x8764 /*GL_BUFFER_SIZE*/,
						&actual_size);
				if (renderer->vbo_shadow[target_buf].generation == 0u)
					renderer->vbo_shadow[target_buf].generation =
						++renderer->vbo_next_generation;
				renderer->vbo_shadow[target_buf].backed =
					actual_size > 0 ? 1u : 0u;
			}
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BUFFER_SUB_DATA: {
		COPY_PAYLOAD(struct gl_payload_buffer_sub_data, value);
		REQUIRE_BYTES(sizeof(value) + value.size);
		renderer->gl.glBufferSubData(
			value.target, (GLintptr)value.offset, value.size,
			value.size ? payload + sizeof(value) : NULL);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_COPY_BUFFER_SUB_DATA: {
		COPY_PAYLOAD(struct gl_payload_copy_buffer_sub_data, value);
		renderer->gl.glCopyBufferSubData(
			value.read_target, value.write_target,
			(GLintptr)value.read_offset, (GLintptr)value.write_offset,
			(GLsizeiptr)value.size);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BIND_BUFFER_BASE: {
		COPY_PAYLOAD(struct gl_payload_bind_buffer_base, value);
		renderer->gl.glBindBufferBase(
			value.target, value.index, value.buffer);
		int slot = buffer_target_slot(value.target, renderer->context_es31);
		if (slot >= 0 && slot != 1)
			renderer->buffer_binding_uncertain[slot] = 1;
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BIND_BUFFER_RANGE: {
		COPY_PAYLOAD(struct gl_payload_bind_buffer_range, value);
		renderer->gl.glBindBufferRange(
			value.target, value.index, value.buffer,
			(GLintptr)value.offset, (GLsizeiptr)value.size);
		int slot = buffer_target_slot(value.target, renderer->context_es31);
		if (slot >= 0 && slot != 1)
			renderer->buffer_binding_uncertain[slot] = 1;
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CREATE_SHADER: {
		COPY_PAYLOAD(struct gl_payload_create_shader, value);
		return reply_value(job, renderer->gl.glCreateShader(value.shader_type));
	}
	case GL_OP_GL_CREATE_PROGRAM:
		return reply_value(job, renderer->gl.glCreateProgram());
	case GL_OP_GL_DELETE_SHADER:
	case GL_OP_GL_DELETE_PROGRAM:
	case GL_OP_GL_COMPILE_SHADER:
	case GL_OP_GL_LINK_PROGRAM:
	case GL_OP_GL_VALIDATE_PROGRAM:
	case GL_OP_GL_USE_PROGRAM: {
		COPY_PAYLOAD(struct gl_payload_id_op, value);
		if (op == GL_OP_GL_DELETE_SHADER)
			renderer->gl.glDeleteShader(value.id);
		else if (op == GL_OP_GL_DELETE_PROGRAM)
			renderer->gl.glDeleteProgram(value.id);
		else if (op == GL_OP_GL_COMPILE_SHADER) {
			/* Boot-phase diagnostic: a guest may recompile its
			 * whole shader set every boot (a cache in volatile
			 * /tmp), and ANGLE's GLSL->D3D compile is a suspected
			 * load-phase cost. Always-on: two counters and one
			 * summary line per 64 compiles are effectively free. */
			static uint64_t compile_count, compile_ns_total;
			uint64_t started_ns = host_now_ns();
			renderer->gl.glCompileShader(value.id);
			compile_ns_total +=
				host_now_ns() - started_ns;
			compile_count++;
			if ((compile_count & 63u) == 1u)
				kiki_run_log_fprintf(stderr, "gl_daemon.log",
				        "[renderer] shader compiles=%llu "
				        "total_ms=%llu\n",
				        (unsigned long long)compile_count,
				        (unsigned long long)(compile_ns_total /
				                             1000000ull));
		} else if (op == GL_OP_GL_LINK_PROGRAM) {
			uint64_t started_ns = host_now_ns();
			renderer->gl.glLinkProgram(value.id);
			uint64_t elapsed_ns = host_now_ns() - started_ns;
			renderer->link_ns_total += elapsed_ns;
			renderer->link_count++;
			if ((renderer->link_count & 63u) == 1u ||
			    elapsed_ns >= UINT64_C(250000000))
				kiki_run_log_fprintf(stderr, "gl_daemon.log",
				        "[renderer] program links=%llu "
				        "total_ms=%llu last_ms=%llu blob_cache=%d\n",
				        (unsigned long long)renderer->link_count,
				        (unsigned long long)(renderer->link_ns_total / 1000000ull),
				        (unsigned long long)(elapsed_ns / 1000000ull),
				        renderer->blob_cache_attached);
		}
		else if (op == GL_OP_GL_VALIDATE_PROGRAM)
			renderer->gl.glValidateProgram(value.id);
		else
			renderer->gl.glUseProgram(value.id);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_ATTACH_SHADER:
	case GL_OP_GL_DETACH_SHADER: {
		COPY_PAYLOAD(struct gl_payload_two_id, value);
		if (op == GL_OP_GL_ATTACH_SHADER)
			renderer->gl.glAttachShader(value.id_a, value.id_b);
		else
			renderer->gl.glDetachShader(value.id_a, value.id_b);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_SHADER_SOURCE: {
		COPY_PAYLOAD(struct gl_payload_shader_source, value);
		char *source = payload_string(
			payload, payload_bytes, sizeof(value), value.source_len);
		if (!source)
			return synchronous ? reply_error(job, "invalid shader source") : -1;
		size_t source_bytes = value.source_len;
		if (patch_external_sampler_source(&source, &source_bytes) != 0) {
			free(source);
			return synchronous
				? reply_error(job, "video shader rewrite allocation failed") : -1;
		}
		const GLchar *sources[] = { source };
		GLint lengths[] = { (GLint)source_bytes };
		renderer->gl.glShaderSource(value.shader_id, 1, sources, lengths);
		free(source);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_GET_SHADER_IV:
	case GL_OP_GL_GET_PROGRAM_IV: {
		COPY_PAYLOAD(struct gl_payload_get_iv, value);
		GLint result = 0;
		if (op == GL_OP_GL_GET_SHADER_IV)
			renderer->gl.glGetShaderiv(value.id, value.pname, &result);
		else
			renderer->gl.glGetProgramiv(value.id, value.pname, &result);
		return reply_value(job, (uint32_t)result);
	}
	case GL_OP_GL_GET_ATTRIB_LOCATION:
	case GL_OP_GL_GET_UNIFORM_LOCATION: {
		COPY_PAYLOAD(struct gl_payload_get_location, value);
		char *name = payload_string(
			payload, payload_bytes, sizeof(value), value.name_len);
		if (!name)
			return reply_error(job, "invalid graphics location name");
		GLint result = op == GL_OP_GL_GET_ATTRIB_LOCATION
			? renderer->gl.glGetAttribLocation(value.program, name)
			: renderer->gl.glGetUniformLocation(value.program, name);
		free(name);
		return reply_location(job, result);
	}
	case GL_OP_GL_GET_UBLOCK_INDEX: {
		COPY_PAYLOAD(struct gl_payload_get_ublock_index, value);
		char *name = payload_string(
			payload, payload_bytes, sizeof(value), value.name_len);
		if (!name)
			return reply_error(job, "invalid uniform-block name");
		GLuint result =
			renderer->gl.glGetUniformBlockIndex(value.program, name);
		free(name);
		return reply_value(job, result);
	}
	case GL_OP_GL_BIND_ATTRIB_LOC: {
		COPY_PAYLOAD(struct gl_payload_bind_attrib_loc, value);
		char *name = payload_string(
			payload, payload_bytes, sizeof(value), value.name_len);
		if (!name)
			return synchronous ? reply_error(job, "invalid attribute name") : -1;
		renderer->gl.glBindAttribLocation(value.program, value.index, name);
		free(name);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_BLOCK_BINDING: {
		COPY_PAYLOAD(struct gl_payload_uniform_block_binding, value);
		renderer->gl.glUniformBlockBinding(
			value.program, value.block_index, value.binding);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_VERTEX_ATTRIB_PTR: {
		COPY_PAYLOAD(struct gl_payload_vap, value);
		renderer->gl.glVertexAttribPointer(
			value.index, value.size, value.type, value.normalized,
			value.stride, (const void *)(uintptr_t)value.offset);
		record_vertex_attrib_pointer_shadow(
			renderer, value.index, value.size, value.type,
			value.stride, value.offset, 0);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_VERTEX_ATTRIB_I_PTR: {
		COPY_PAYLOAD(struct gl_payload_vap_i, value);
		renderer->gl.glVertexAttribIPointer(
			value.index, value.size, value.type, value.stride,
			(const void *)(uintptr_t)value.offset);
		record_vertex_attrib_pointer_shadow(
			renderer, value.index, value.size, value.type,
			value.stride, value.offset, 1);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_ENABLE_VERTEX_ATTRIB:
	case GL_OP_GL_DISABLE_VERTEX_ATTRIB: {
		COPY_PAYLOAD(struct gl_payload_1u, value);
		if (op == GL_OP_GL_ENABLE_VERTEX_ATTRIB)
			renderer->gl.glEnableVertexAttribArray(value.v);
		else
			renderer->gl.glDisableVertexAttribArray(value.v);
		if (renderer->current_vao_tracked && renderer->vao_shadow &&
		    renderer->current_vao < KIKI_GL_VAO_SHADOW_CAPACITY &&
		    value.v < (uint32_t)renderer->max_vertex_attribs) {
			uint32_t bit = (uint32_t)1u << value.v;
			if (op == GL_OP_GL_ENABLE_VERTEX_ATTRIB)
				renderer->vao_shadow[renderer->current_vao].enabled_mask |= bit;
			else
				renderer->vao_shadow[renderer->current_vao].enabled_mask &= ~bit;
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_VERTEX_ATTRIB_DIVISOR: {
		COPY_PAYLOAD(struct gl_payload_2u, value);
		renderer->gl.glVertexAttribDivisor(value.a, value.b);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_VERTEX_ATTRIB_4F: {
		COPY_PAYLOAD(struct gl_payload_vertex_attrib_4f, value);
		renderer->gl.glVertexAttrib4f(
			value.index, value.x, value.y, value.z, value.w);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_VERTEX_ATTRIB_I_4UI: {
		COPY_PAYLOAD(struct gl_payload_vertex_attrib_i4ui, value);
		renderer->gl.glVertexAttribI4ui(
			value.index, value.x, value.y, value.z, value.w);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_1I: {
		COPY_PAYLOAD(struct gl_payload_uniform_1i, value);
		renderer->gl.glUniform1i(value.location, value.value);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_2I: {
		COPY_PAYLOAD(struct gl_payload_uniform_2i, value);
		renderer->gl.glUniform2i(value.location, value.v0, value.v1);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_3I: {
		COPY_PAYLOAD(struct gl_payload_uniform_3i, value);
		renderer->gl.glUniform3i(
			value.location, value.v0, value.v1, value.v2);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_4I: {
		COPY_PAYLOAD(struct gl_payload_uniform_4i, value);
		renderer->gl.glUniform4i(
			value.location, value.v0, value.v1, value.v2, value.v3);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_1F: {
		COPY_PAYLOAD(struct gl_payload_uniform_1f, value);
		renderer->gl.glUniform1f(value.location, value.v0);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_2F: {
		COPY_PAYLOAD(struct gl_payload_uniform_2f, value);
		renderer->gl.glUniform2f(value.location, value.v0, value.v1);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_3F: {
		COPY_PAYLOAD(struct gl_payload_uniform_3f, value);
		renderer->gl.glUniform3f(
			value.location, value.v0, value.v1, value.v2);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_4F: {
		COPY_PAYLOAD(struct gl_payload_uniform_4f, value);
		renderer->gl.glUniform4f(
			value.location, value.v0, value.v1, value.v2, value.v3);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_1UI: {
		COPY_PAYLOAD(struct gl_payload_uniform_1ui, value);
		renderer->gl.glUniform1ui(value.location, value.v0);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_1IV:
	case GL_OP_GL_UNIFORM_2IV: {
		COPY_PAYLOAD(struct gl_payload_uniform_xiv, value);
		uint32_t components =
			op == GL_OP_GL_UNIFORM_2IV ? 2u : 1u;
		if (value.count < 0 ||
		    (uint32_t)value.count >
			    UINT32_MAX / (components * sizeof(GLint)))
			return -1;
		size_t bytes =
			(size_t)value.count * components * sizeof(GLint);
		REQUIRE_BYTES(sizeof(value) + bytes);
		const GLint *values =
			(const GLint *)(const void *)(payload + sizeof(value));
		if (op == GL_OP_GL_UNIFORM_1IV)
			renderer->gl.glUniform1iv(
				value.location, value.count, values);
		else
			renderer->gl.glUniform2iv(
				value.location, value.count, values);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_1UIV: {
		COPY_PAYLOAD(struct gl_payload_uniform_xiv, value);
		if (value.count < 0 ||
		    (uint32_t)value.count > UINT32_MAX / sizeof(GLuint))
			return -1;
		size_t bytes = (size_t)value.count * sizeof(GLuint);
		REQUIRE_BYTES(sizeof(value) + bytes);
		renderer->gl.glUniform1uiv(
			value.location, value.count,
			(const GLuint *)(const void *)(payload + sizeof(value)));
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_1FV:
	case GL_OP_GL_UNIFORM_2FV:
	case GL_OP_GL_UNIFORM_3FV:
	case GL_OP_GL_UNIFORM_4FV: {
		COPY_PAYLOAD(struct gl_payload_uniform_xfv, value);
		uint32_t components =
			op == GL_OP_GL_UNIFORM_1FV ? 1u :
			op == GL_OP_GL_UNIFORM_2FV ? 2u :
			op == GL_OP_GL_UNIFORM_3FV ? 3u : 4u;
		if (value.count < 0 ||
		    (uint32_t)value.count >
			    UINT32_MAX / (components * sizeof(GLfloat)))
			return -1;
		size_t bytes =
			(size_t)value.count * components * sizeof(GLfloat);
		REQUIRE_BYTES(sizeof(value) + bytes);
		const GLfloat *values =
			(const GLfloat *)(const void *)(payload + sizeof(value));
		if (op == GL_OP_GL_UNIFORM_1FV)
			renderer->gl.glUniform1fv(
				value.location, value.count, values);
		else if (op == GL_OP_GL_UNIFORM_2FV)
			renderer->gl.glUniform2fv(
				value.location, value.count, values);
		else if (op == GL_OP_GL_UNIFORM_3FV)
			renderer->gl.glUniform3fv(
				value.location, value.count, values);
		else
			renderer->gl.glUniform4fv(
				value.location, value.count, values);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_MATRIX_3FV: {
		COPY_PAYLOAD(struct gl_payload_uniform_matrix_3fv, value);
		if (value.count < 0 ||
		    (uint32_t)value.count >
			    UINT32_MAX / (9u * sizeof(GLfloat)))
			return -1;
		size_t bytes =
			(size_t)value.count * 9u * sizeof(GLfloat);
		REQUIRE_BYTES(sizeof(value) + bytes);
		renderer->gl.glUniformMatrix3fv(
			value.location, value.count, value.transpose,
			(const GLfloat *)(const void *)(payload + sizeof(value)));
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_UNIFORM_MATRIX4FV: {
		COPY_PAYLOAD(struct gl_payload_uniform_matrix4fv, value);
		if (value.count < 0 ||
		    (uint32_t)value.count > (UINT32_MAX / (16u * sizeof(GLfloat))))
			return -1;
		size_t bytes = (size_t)value.count * 16u * sizeof(GLfloat);
		REQUIRE_BYTES(sizeof(value) + bytes);
		renderer->gl.glUniformMatrix4fv(
			value.location, value.count, value.transpose,
			(const GLfloat *)(const void *)(payload + sizeof(value)));
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DRAW_ARRAYS: {
		COPY_PAYLOAD(struct gl_payload_draw_arrays, value);
		uint32_t disabled = 0;
		if (value.count > 0 && value.first >= 0)
			disabled = make_draw_vertex_arrays_safe(
				renderer, (uint64_t)value.first + (uint64_t)value.count);
		renderer->gl.glDrawArrays(value.mode, value.first, value.count);
		restore_disabled_vertex_arrays(renderer, disabled);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DRAW_ELEMENTS: {
		COPY_PAYLOAD(struct gl_payload_draw_elements, value);
		/* Index values are unknown here; use the index count as a vertex-extent
		 * estimate (the zero floor covers small draws) so an orphaned attribute
		 * buffer is never left NULL-backed. */
		uint32_t disabled = 0;
		if (value.count > 0)
			disabled = make_draw_vertex_arrays_safe(
				renderer, (uint64_t)value.count);
		renderer->gl.glDrawElements(
			value.mode, value.count, value.type,
			(const void *)(uintptr_t)value.offset);
		restore_disabled_vertex_arrays(renderer, disabled);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DRAW_RANGE_ELEMENTS: {
		COPY_PAYLOAD(struct gl_payload_draw_range_elements, value);
		/* end is the highest index the draw may reference. */
		uint32_t disabled = 0;
		if (value.count > 0)
			disabled = make_draw_vertex_arrays_safe(
				renderer, (uint64_t)value.end + 1u);
		renderer->gl.glDrawRangeElements(
			value.mode, value.start, value.end, value.count,
			value.type, (const void *)(uintptr_t)value.offset);
		restore_disabled_vertex_arrays(renderer, disabled);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DRAW_ARRAYS_INSTANCED: {
		COPY_PAYLOAD(struct gl_payload_draw_arrays_instanced, value);
		renderer->gl.glDrawArraysInstanced(
			value.mode, value.first, value.count, value.instances);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DRAW_ELEMENTS_INSTANCED: {
		COPY_PAYLOAD(struct gl_payload_draw_elements_instanced, value);
		GLint draw_ebo = 0;
		renderer->gl.glGetIntegerv(
			0x8895u /* GL_ELEMENT_ARRAY_BUFFER_BINDING */, &draw_ebo);
		if (draw_ebo == 0) {
			(void)kiki_run_log_printf(
				"gl_draw.log",
				"DRAW_ELEMENTS_INSTANCED skipped: no EBO "
				"mode=0x%x count=%d type=0x%x offset=%llu "
				"instances=%d\n",
				(unsigned)value.mode, (int)value.count,
				(unsigned)value.type,
				(unsigned long long)value.offset,
				(int)value.instances);
			REPLY_OK_IF_SYNC();
		}
		renderer->gl.glDrawElementsInstanced(
			value.mode, value.count, value.type,
			(const void *)(uintptr_t)value.offset, value.instances);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DRAW_BUFFERS: {
		COPY_PAYLOAD(struct gl_payload_draw_buffers, value);
		size_t bytes = 0;
		if (multiply_size(value.count, sizeof(GLenum), &bytes) != 0)
			return -1;
		REQUIRE_BYTES(sizeof(value) + bytes);
		renderer->gl.glDrawBuffers(
			(GLsizei)value.count,
			(const GLenum *)(const void *)(payload + sizeof(value)));
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_ENABLE:
	case GL_OP_GL_DISABLE: {
		COPY_PAYLOAD(struct gl_payload_enable, value);
		if (op == GL_OP_GL_ENABLE)
			renderer->gl.glEnable(value.cap);
		else
			renderer->gl.glDisable(value.cap);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BLEND_FUNC: {
		COPY_PAYLOAD(struct gl_payload_blend_func, value);
		/* The established renderer drops the title's spurious ZERO/ZERO update;
		 * applying it turns every later alpha-blended draw black. */
		if (value.sfactor || value.dfactor)
			renderer->gl.glBlendFunc(value.sfactor, value.dfactor);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BLEND_FUNC_SEPARATE: {
		COPY_PAYLOAD(struct gl_payload_blend_func_separate, value);
		if (value.srcRGB || value.dstRGB || value.srcA || value.dstA)
			renderer->gl.glBlendFuncSeparate(
				value.srcRGB, value.dstRGB, value.srcA, value.dstA);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BLEND_EQUATION: {
		COPY_PAYLOAD(struct gl_payload_1u, value);
		renderer->gl.glBlendEquation(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BLEND_EQUATION_SEPARATE: {
		COPY_PAYLOAD(struct gl_payload_blend_eq_separate, value);
		renderer->gl.glBlendEquationSeparate(value.modeRGB, value.modeA);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BLEND_COLOR: {
		COPY_PAYLOAD(struct gl_payload_4f, value);
		renderer->gl.glBlendColor(
			value.a, value.b, value.c, value.d);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_STENCIL_FUNC: {
		COPY_PAYLOAD(struct gl_payload_3u, value);
		renderer->gl.glStencilFunc(value.a, (GLint)value.b, value.c);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_STENCIL_OP: {
		COPY_PAYLOAD(struct gl_payload_3u, value);
		renderer->gl.glStencilOp(value.a, value.b, value.c);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_STENCIL_MASK: {
		COPY_PAYLOAD(struct gl_payload_1u, value);
		renderer->gl.glStencilMask(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DEPTH_FUNC: {
		COPY_PAYLOAD(struct gl_payload_depth_func, value);
		renderer->gl.glDepthFunc(value.func);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DEPTH_MASK: {
		COPY_PAYLOAD(struct gl_payload_byte_param, value);
		renderer->gl.glDepthMask(value.value);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_DEPTH_RANGEF: {
		COPY_PAYLOAD(struct gl_payload_2f, value);
		renderer->gl.glDepthRangef(value.a, value.b);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CULL_FACE: {
		COPY_PAYLOAD(struct gl_payload_enable, value);
		renderer->gl.glCullFace(value.cap);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_COLOR_MASK: {
		COPY_PAYLOAD(struct gl_payload_color_mask, value);
		renderer->gl.glColorMask(
			value.r, value.g, value.b, value.a);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_FRONT_FACE: {
		COPY_PAYLOAD(struct gl_payload_1u, value);
		renderer->gl.glFrontFace(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_POLYGON_OFFSET: {
		COPY_PAYLOAD(struct gl_payload_2f, value);
		renderer->gl.glPolygonOffset(value.a, value.b);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CLEAR_DEPTHF: {
		COPY_PAYLOAD(struct gl_payload_1f, value);
		renderer->gl.glClearDepthf(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CLEAR_STENCIL: {
		COPY_PAYLOAD(struct gl_payload_1i, value);
		renderer->gl.glClearStencil(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_SCISSOR: {
		COPY_PAYLOAD(struct gl_payload_rect, value);
		renderer->gl.glScissor(value.x, value.y, value.w, value.h);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_LINE_WIDTH: {
		COPY_PAYLOAD(struct gl_payload_1f, value);
		renderer->gl.glLineWidth(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_ACTIVE_TEXTURE: {
		COPY_PAYLOAD(struct gl_payload_active_texture, value);
		renderer->gl.glActiveTexture(value.texture_unit);
		if (value.texture_unit >= GL_TEXTURE0 &&
		    value.texture_unit < GL_TEXTURE0 + KIKI_GL_TEXTURE_UNIT_CAPACITY)
			renderer->active_texture_unit = value.texture_unit - GL_TEXTURE0;
		else if (value.texture_unit >= GL_TEXTURE0)
			renderer->active_texture_unit = KIKI_GL_TEXTURE_UNIT_CAPACITY;
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_IMAGE_2D_VIDEO: {
		kiki_video_frame_view_t *retained_view = NULL;
		if (job->retained_video_cursor < job->retained_video_count)
			retained_view =
				&job->retained_video_views[job->retained_video_cursor++];
		COPY_PAYLOAD(struct gl_payload_tex_image_2d_video, legacy);
		struct gl_payload_tex_image_2d_video_stream value = {
			legacy.target, legacy.internal_format,
			legacy.requested_width, legacy.requested_height,
			legacy.format, legacy.type, legacy.token, 0,
		};
		int result = upload_video_texture(renderer, &value, retained_view);
		if (result != 0)
			return result;
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_IMAGE_2D_VIDEO_STREAM: {
		kiki_video_frame_view_t *retained_view = NULL;
		if (job->retained_video_cursor < job->retained_video_count)
			retained_view =
				&job->retained_video_views[job->retained_video_cursor++];
		COPY_PAYLOAD(struct gl_payload_tex_image_2d_video_stream, value);
		int result = upload_video_texture(renderer, &value, retained_view);
		if (result != 0)
			return result;
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_IMAGE_2D: {
		COPY_PAYLOAD(struct gl_payload_tex_image_2d, value);
		REQUIRE_BYTES(sizeof(value) + value.data_size);
		if (value.data_size) {
			size_t required = 0;
			if (texture_upload_span(
			        renderer, value.width, value.height,
			        value.format, value.type, &required) != 0 ||
			    value.data_size < required)
				return synchronous
					? reply_error(job, "unsafe texture upload span") : -1;
		}
		GLuint texture = renderer_bound_texture(renderer, value.target);
		int immutable = texture &&
			texture_has_immutable_storage(
				renderer, value.target, texture);
		kiki_gl_texture_storage_t *storage = !immutable && texture
			? texture_storage_entry(
				renderer, value.target, value.level, texture, 1)
			: NULL;
		if (value.data_size == 0 &&
		    renderer->config.null_teximage_retains_video) {
			kiki_gl_video_texture_t *video =
				video_texture_state(renderer, texture, 0);
			if (video && video->decoded &&
			    video->storage_width == (uint32_t)value.width &&
			    video->storage_height == (uint32_t)value.height)
				REPLY_OK_IF_SYNC();
		}
		int has_native_pin = !immutable && value.level == 0 &&
			bound_video_texture_has_native_pin(renderer, value.target);
		int check_bc_redef = !immutable && texture &&
			((storage && storage->compressed_native) ||
			 texture_storage_has_native_bc(renderer, value.target, texture, 1));
		int used_subimage = 0;
		GLenum tex_error = 0;
		if (has_native_pin || check_bc_redef)
			save_pending_guest_errors(renderer);
		if (!has_native_pin && storage && !storage->compressed_native && value.data_size &&
		    storage->width == value.width &&
		    storage->height == value.height &&
		    storage->internal_format == value.internal_format &&
		    storage->format == value.format &&
		    storage->type == value.type) {
			used_subimage = 1;
			renderer->gl.glTexSubImage2D(
				value.target, value.level, 0, 0,
				value.width, value.height, value.format, value.type,
				payload + sizeof(value));
		} else {
			renderer->gl.glTexImage2D(
				value.target, value.level, value.internal_format,
				value.width, value.height, value.border,
				value.format, value.type,
				value.data_size ? payload + sizeof(value) : NULL);
		}
		if (has_native_pin || check_bc_redef)
			tex_error = take_internal_gl_error(renderer);
		if (!immutable) {
			if (storage && tex_error == 0) {
				storage->width = value.width;
				storage->height = value.height;
				storage->internal_format = value.internal_format;
				storage->format = value.format;
				storage->type = value.type;
				storage->undefined = value.data_size == 0;
				storage->immutable = 0;
				storage->compressed_native = 0;
			}
			if (tex_error == 0 && check_bc_redef &&
			    texture_storage_has_native_bc(renderer, value.target, texture, 1))
				(void)demote_native_bc_texture_to_rgba(
					renderer, value.target, texture);
			mark_bound_video_texture_dirty(renderer, value.target,
				!used_subimage && value.level == 0 && tex_error == 0);
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_SUB_IMAGE_2D: {
		COPY_PAYLOAD(struct gl_payload_tex_sub_image_2d, value);
		REQUIRE_BYTES(sizeof(value) + value.data_size);
		size_t required = 0;
		if (!value.data_size || texture_upload_span(
		        renderer, value.width, value.height,
		        value.format, value.type, &required) != 0 ||
		    value.data_size < required)
			return synchronous
				? reply_error(job, "unsafe texture update span") : -1;
		GLuint texture = renderer_bound_texture(renderer, value.target);
		if (texture &&
		    texture_storage_has_native_bc(renderer, value.target, texture, 1))
			(void)demote_native_bc_texture_to_rgba(
				renderer, value.target, texture);
		renderer->gl.glTexSubImage2D(
			value.target, value.level, value.xoffset, value.yoffset,
			value.width, value.height, value.format, value.type,
			value.data_size ? payload + sizeof(value) : NULL);
		mark_texture_level_defined(
			renderer, value.target, value.level);
		mark_bound_video_texture_dirty(renderer, value.target, 0);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_IMAGE_3D: {
		COPY_PAYLOAD(struct gl_payload_tex_image_3d, value);
		REQUIRE_BYTES(sizeof(value) + value.data_size);
		if (value.data_size) {
			size_t required = 0;
			if (texture_upload_3d_span(
			        renderer, value.width, value.height, value.depth,
			        value.format, value.type, &required) != 0 ||
			    value.data_size < required)
				return synchronous
					? reply_error(job, "unsafe 3D texture upload span") : -1;
		}
		renderer->gl.glTexImage3D(
			value.target, value.level, value.internal_format,
			value.width, value.height, value.depth, value.border,
			value.format, value.type,
			value.data_size ? payload + sizeof(value) : NULL);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_SUB_IMAGE_3D: {
		COPY_PAYLOAD(struct gl_payload_tex_sub_image_3d, value);
		REQUIRE_BYTES(sizeof(value) + value.data_size);
		size_t required = 0;
		if (!value.data_size || texture_upload_3d_span(
		        renderer, value.width, value.height, value.depth,
		        value.format, value.type, &required) != 0 ||
		    value.data_size < required)
			return synchronous
				? reply_error(job, "unsafe 3D texture update span") : -1;
		renderer->gl.glTexSubImage3D(
			value.target, value.level,
			value.xoffset, value.yoffset, value.zoffset,
			value.width, value.height, value.depth,
			value.format, value.type,
			value.data_size ? payload + sizeof(value) : NULL);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_STORAGE_2D: {
		COPY_PAYLOAD(struct gl_payload_tex_storage_2d, value);
		GLuint texture = renderer_bound_texture(renderer, value.target);
		int immutable = texture &&
			texture_has_immutable_storage(
				renderer, value.target, texture);
		GLint was_immutable = 0;
		if (texture && value.target == GL_TEXTURE_2D && !immutable)
			renderer->gl.glGetTexParameteriv(
				value.target, GL_TEXTURE_IMMUTABLE_FORMAT,
				&was_immutable);
		int maximum_levels = 0;
		int dimension = value.width > value.height
			? value.width : value.height;
		while (dimension > 0) {
			maximum_levels++;
			dimension >>= 1;
		}
		int track = texture && value.target == GL_TEXTURE_2D &&
			value.levels > 0 && value.levels <= maximum_levels &&
			value.width > 0 && value.height > 0 &&
			!immutable && !was_immutable;
		uint32_t available_slots =
			(KIKI_GL_TEXTURE_STORAGE_CAPACITY -
			 renderer->texture_storage_live_count) +
			(texture ? texture_storage_count_for_texture(renderer, texture) : 0u);
		GLenum storage_internal_format = value.internal_format;
		int compressed_native = 0;
		if (is_s3tc_bc_format(value.internal_format)) {
			if (track && available_slots >= (uint32_t)value.levels &&
			    bc_format_supported(renderer, value.internal_format) &&
			    (value.width & 3) == 0 && (value.height & 3) == 0) {
				compressed_native = 1;
			} else {
				storage_internal_format = GL_RGBA8;
			}
		}
		renderer->gl.glTexStorage2D(
			value.target, value.levels, storage_internal_format,
			value.width, value.height);
		GLint storage_created = 0;
		if (track)
			renderer->gl.glGetTexParameteriv(
				value.target, GL_TEXTURE_IMMUTABLE_FORMAT,
				&storage_created);
		if (track && storage_created) {
			forget_texture_storage(renderer, texture);
			for (GLint level = 0; level < value.levels; ++level) {
				kiki_gl_texture_storage_t *storage =
					texture_storage_entry(
						renderer, value.target, level, texture, 1);
				if (!storage)
					break;
				GLsizei level_w = value.width >> level;
				GLsizei level_h = value.height >> level;
				storage->width = level_w > 0 ? level_w : 1;
				storage->height = level_h > 0 ? level_h : 1;
				storage->internal_format = (GLint)storage_internal_format;
				storage->undefined = 1;
				storage->immutable = 1;
				storage->compressed_native = (uint8_t)compressed_native;
			}
			mark_bound_video_texture_dirty(renderer, value.target, 1);
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_STORAGE_3D: {
		COPY_PAYLOAD(struct gl_payload_tex_storage_3d, value);
		renderer->gl.glTexStorage3D(
			value.target, value.levels, value.internal_format,
			value.width, value.height, value.depth);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_STORAGE_3D_MS: {
		COPY_PAYLOAD(struct gl_payload_tex_storage_3d_ms, value);
		if (renderer->gl.glTexStorage3DMultisample)
			renderer->gl.glTexStorage3DMultisample(
				value.target, value.samples, value.internal_format,
				value.width, value.height, value.depth,
				value.fixed_sample_locations);
		else
			renderer->gl.glTexStorage3D(
				value.target, 1, value.internal_format,
				value.width, value.height, value.depth);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_PARAMETER_I: {
		COPY_PAYLOAD(struct gl_payload_tex_parameter_i, value);
		renderer->gl.glTexParameteri(
			value.target, value.pname, value.param);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_TEX_PARAMETER_F: {
		COPY_PAYLOAD(struct gl_payload_tex_param_f, value);
		renderer->gl.glTexParameterf(
			value.target, value.pname, value.param);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_PIXEL_STORE_I: {
		COPY_PAYLOAD(struct gl_payload_pixel_store_i, value);
		int valid = 1;
		switch (value.pname) {
		case GL_UNPACK_ALIGNMENT:
			valid = value.param == 1 || value.param == 2 ||
			        value.param == 4 || value.param == 8;
			if (valid)
				renderer->unpack_alignment = value.param;
			break;
		case GL_UNPACK_ROW_LENGTH:
			valid = value.param >= 0;
			if (valid)
				renderer->unpack_row_length = value.param;
			break;
		case GL_UNPACK_SKIP_ROWS:
			valid = value.param >= 0;
			if (valid)
				renderer->unpack_skip_rows = value.param;
			break;
		case GL_UNPACK_SKIP_PIXELS:
			valid = value.param >= 0;
			if (valid)
				renderer->unpack_skip_pixels = value.param;
			break;
		case GL_UNPACK_IMAGE_HEIGHT:
			valid = value.param >= 0;
			if (valid)
				renderer->unpack_image_height = value.param;
			break;
		case GL_UNPACK_SKIP_IMAGES:
			valid = value.param >= 0;
			if (valid)
				renderer->unpack_skip_images = value.param;
			break;
		default:
			break;
		}
		if (!valid)
			return synchronous
				? reply_error(job, "invalid pixel-store state") : -1;
		renderer->gl.glPixelStorei(value.pname, value.param);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_COMPRESSED_TEX_IMAGE_2D: {
		COPY_PAYLOAD(struct gl_payload_compressed_tex_image_2d, value);
		REQUIRE_BYTES(sizeof(value) + value.image_size);
		if (renderer->pixel_unpack_buffer)
			return synchronous
				? reply_error(job, "compressed PBO uploads are unsupported") : -1;
		GLuint texture = renderer_bound_texture(renderer, value.target);
		int immutable = texture &&
			texture_has_immutable_storage(
				renderer, value.target, texture);
		int has_native_pin = !immutable && value.level == 0 &&
			bound_video_texture_has_native_pin(renderer, value.target);
		int uploaded_native_bc = 0;
		int commit_storage = 1;
		GLint recorded_format = (GLint)value.internal_format;
		if (is_s3tc_bc_format(value.internal_format)) {
			size_t block_bytes = s3tc_bc_block_bytes(value.internal_format);
			if (validate_bc_image_size(
			        value.width, value.height, block_bytes,
			        value.image_size) != 0)
				return synchronous
					? reply_error(job,
						value.internal_format ==
						GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
							? "invalid BC3 texture upload"
							: "invalid BC1 texture upload") : -1;
			if (!immutable &&
			    can_use_native_bc_image(
			        renderer, value.target, value.level, texture,
			        value.internal_format, value.width, value.height,
			        value.border)) {
				save_pending_guest_errors(renderer);
				renderer->gl.glCompressedTexImage2D(
					value.target, value.level, value.internal_format,
					value.width, value.height, value.border, value.image_size,
					value.image_size ? payload + sizeof(value) : NULL);
				if (take_internal_gl_error(renderer) == 0) {
					uploaded_native_bc = 1;
					atomic_fetch_add_explicit(
						&renderer->native_bc_uploads, 1,
						memory_order_relaxed);
				} else {
					commit_storage = 0;
				}
			} else {
				/* Keep the mip chain representation uniform if another level
				 * was previously uploaded as native BC on this mutable texture. */
				if (!immutable && texture &&
				    texture_storage_has_native_bc(
				        renderer, value.target, texture, 1))
					(void)demote_native_bc_texture_to_rgba(
						renderer, value.target, texture);
				if (value.internal_format ==
				    GL_COMPRESSED_RGBA_S3TC_DXT5_EXT) {
					uint8_t *rgba = NULL;
					if (decode_bc3_image(
					        value.width, value.height, payload + sizeof(value),
					        value.image_size, &rgba) != 0)
						return synchronous
							? reply_error(job, "invalid BC3 texture upload") : -1;
					if (has_native_pin)
						save_pending_guest_errors(renderer);
					upload_tight_rgba_level(
						renderer, value.target, value.level, GL_RGBA,
						value.width, value.height, value.border, rgba);
					if (has_native_pin && take_internal_gl_error(renderer) != 0)
						commit_storage = 0;
					free(rgba);
					recorded_format = GL_RGBA;
				} else {
					uint8_t *rgba = NULL;
					if (decode_bc1_image(
					        value.width, value.height, payload + sizeof(value),
					        value.image_size,
					        value.internal_format ==
							GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
					        &rgba) != 0)
						return synchronous
							? reply_error(job, "invalid BC1 texture upload") : -1;
					if (has_native_pin)
						save_pending_guest_errors(renderer);
					upload_tight_rgba_level(
						renderer, value.target, value.level, GL_RGBA,
						value.width, value.height, value.border, rgba);
					if (has_native_pin && take_internal_gl_error(renderer) != 0)
						commit_storage = 0;
					free(rgba);
					recorded_format = GL_RGBA;
				}
			}
		} else {
			int check_other_err = has_native_pin ||
				(!immutable && texture &&
				 texture_storage_has_native_bc(renderer, value.target, texture, 1));
			if (check_other_err)
				save_pending_guest_errors(renderer);
			renderer->gl.glCompressedTexImage2D(
				value.target, value.level, value.internal_format,
				value.width, value.height, value.border, value.image_size,
				value.image_size ? payload + sizeof(value) : NULL);
			if (check_other_err && take_internal_gl_error(renderer) != 0)
				commit_storage = 0;
		}
		if (!immutable) {
			if (commit_storage) {
				kiki_gl_texture_storage_t *storage = texture
					? texture_storage_entry(
						renderer, value.target, value.level, texture, 1)
					: NULL;
				if (storage) {
					storage->width = value.width;
					storage->height = value.height;
					storage->internal_format = recorded_format;
					storage->format = 0;
					storage->type = 0;
					storage->undefined = 0;
					storage->immutable = 0;
					storage->compressed_native = (uint8_t)uploaded_native_bc;
				}
			}
			mark_bound_video_texture_dirty(renderer, value.target,
				value.level == 0 && commit_storage);
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_COMPRESSED_TEX_SUB_IMAGE_2D: {
		COPY_PAYLOAD(struct gl_payload_compressed_tex_sub_image_2d, value);
		REQUIRE_BYTES(sizeof(value) + value.image_size);
		if (renderer->pixel_unpack_buffer)
			return synchronous
				? reply_error(job, "compressed PBO updates are unsupported") : -1;
		int sub_ok = 1;
		if (is_s3tc_bc_format(value.format)) {
			size_t block_bytes = s3tc_bc_block_bytes(value.format);
			if (validate_bc_image_size(
			        value.width, value.height, block_bytes,
			        value.image_size) != 0)
				return synchronous
					? reply_error(job,
						value.format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
							? "invalid BC3 texture update"
							: "invalid BC1 texture update") : -1;
			GLuint texture = renderer_bound_texture(renderer, value.target);
			kiki_gl_texture_storage_t *storage = texture
				? texture_storage_entry(
					renderer, value.target, value.level, texture, 0)
				: NULL;
			int aligned_native_sub = storage && storage->compressed_native &&
				storage->internal_format == (GLint)value.format &&
				value.xoffset >= 0 && value.yoffset >= 0 &&
				(value.xoffset & 3) == 0 && (value.yoffset & 3) == 0 &&
				((value.width & 3) == 0 ||
				 value.xoffset + value.width == storage->width) &&
				((value.height & 3) == 0 ||
				 value.yoffset + value.height == storage->height);
			if (storage && storage->compressed_native && !aligned_native_sub &&
			    !storage->immutable) {
				if (demote_native_bc_texture_to_rgba(
				        renderer, value.target, texture) == 0)
					storage = texture_storage_entry(
						renderer, value.target, value.level, texture, 0);
			}
			if (storage && storage->compressed_native) {
				save_pending_guest_errors(renderer);
				renderer->gl.glCompressedTexSubImage2D(
					value.target, value.level, value.xoffset, value.yoffset,
					value.width, value.height, value.format, value.image_size,
					value.image_size ? payload + sizeof(value) : NULL);
				if (take_internal_gl_error(renderer) == 0)
					atomic_fetch_add_explicit(
						&renderer->native_bc_uploads, 1,
						memory_order_relaxed);
				else
					sub_ok = 0;
			} else if (value.format == GL_COMPRESSED_RGBA_S3TC_DXT5_EXT) {
				uint8_t *rgba = NULL;
				if (decode_bc3_image(
				        value.width, value.height, payload + sizeof(value),
				        value.image_size, &rgba) != 0)
					return synchronous
						? reply_error(job, "invalid BC3 texture update") : -1;
				update_tight_rgba(
					renderer, value.target, value.level,
					value.xoffset, value.yoffset, value.width, value.height, rgba);
				free(rgba);
			} else {
				uint8_t *rgba = NULL;
				if (decode_bc1_image(
				        value.width, value.height, payload + sizeof(value),
				        value.image_size,
				        value.format == GL_COMPRESSED_RGBA_S3TC_DXT1_EXT,
				        &rgba) != 0)
					return synchronous
						? reply_error(job, "invalid BC1 texture update") : -1;
				update_tight_rgba(
					renderer, value.target, value.level,
					value.xoffset, value.yoffset, value.width, value.height, rgba);
				free(rgba);
			}
		} else {
			renderer->gl.glCompressedTexSubImage2D(
				value.target, value.level, value.xoffset, value.yoffset,
				value.width, value.height, value.format, value.image_size,
				value.image_size ? payload + sizeof(value) : NULL);
		}
		if (sub_ok) {
			mark_texture_level_defined(
				renderer, value.target, value.level);
			mark_bound_video_texture_dirty(renderer, value.target, 0);
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_COMPRESSED_TEX_IMAGE_3D: {
		COPY_PAYLOAD(struct gl_payload_compressed_tex_image_3d, value);
		REQUIRE_BYTES(sizeof(value) + value.image_size);
		if (renderer->pixel_unpack_buffer)
			return synchronous
				? reply_error(job, "compressed PBO uploads are unsupported") : -1;
		renderer->gl.glCompressedTexImage3D(
			value.target, value.level, value.internal_format,
			value.width, value.height, value.depth, value.border,
			value.image_size,
			value.image_size ? payload + sizeof(value) : NULL);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_COMPRESSED_TEX_SUB_IMAGE_3D: {
		COPY_PAYLOAD(struct gl_payload_compressed_tex_sub_image_3d, value);
		REQUIRE_BYTES(sizeof(value) + value.image_size);
		if (renderer->pixel_unpack_buffer)
			return synchronous
				? reply_error(job, "compressed PBO updates are unsupported") : -1;
		renderer->gl.glCompressedTexSubImage3D(
			value.target, value.level,
			value.xoffset, value.yoffset, value.zoffset,
			value.width, value.height, value.depth, value.format,
			value.image_size,
			value.image_size ? payload + sizeof(value) : NULL);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_FRAMEBUFFER_TEX_2D: {
		COPY_PAYLOAD(struct gl_payload_framebuffer_tex_2d, value);
		int check_err = renderer->deferred_native_texture_count > 0 ||
			fbo_has_tracked_attachment(
				renderer, value.target, value.attachment);
		if (check_err)
			save_pending_guest_errors(renderer);
		renderer->gl.glFramebufferTexture2D(
			value.target, value.attachment, value.textarget,
			value.texture, value.level);
		GLenum fb_err = check_err ? take_internal_gl_error(renderer) : 0;
		if (fb_err == 0)
			track_fbo_texture_attachment(
				renderer, value.target, value.attachment, value.texture);
		if (value.attachment == GL_COLOR_ATTACHMENT0 && value.texture) {
			kiki_gl_texture_storage_t *storage =
				texture_storage_entry(
					renderer, value.textarget, value.level,
					value.texture, 0);
			if (storage && storage->undefined) {
				clear_undefined_render_target(
					renderer, value.textarget,
					value.texture, value.level);
				storage->undefined = 0;
			}
		}
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_FRAMEBUFFER_TEX_LAYER: {
		COPY_PAYLOAD(struct gl_payload_framebuffer_tex_layer, value);
		int check_err = renderer->deferred_native_texture_count > 0 ||
			fbo_has_tracked_attachment(
				renderer, value.target, value.attachment);
		if (check_err)
			save_pending_guest_errors(renderer);
		renderer->gl.glFramebufferTextureLayer(
			value.target, value.attachment, value.texture,
			value.level, value.layer);
		GLenum fb_err = check_err ? take_internal_gl_error(renderer) : 0;
		if (fb_err == 0)
			track_fbo_texture_attachment(
				renderer, value.target, value.attachment, value.texture);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_FB_TEX_2D_MS_EXT: {
		COPY_PAYLOAD(struct gl_payload_fb_tex_2d_ms, value);
		int check_err = renderer->deferred_native_texture_count > 0 ||
			fbo_has_tracked_attachment(
				renderer, value.target, value.attachment);
		if (check_err)
			save_pending_guest_errors(renderer);
		if (renderer->gl.glFramebufferTexture2DMultisampleEXT)
			renderer->gl.glFramebufferTexture2DMultisampleEXT(
				value.target, value.attachment, value.textarget,
				value.texture, value.level, value.samples);
		else
			renderer->gl.glFramebufferTexture2D(
				value.target, value.attachment, value.textarget,
				value.texture, value.level);
		GLenum fb_err = check_err ? take_internal_gl_error(renderer) : 0;
		if (fb_err == 0)
			track_fbo_texture_attachment(
				renderer, value.target, value.attachment, value.texture);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_FRAMEBUFFER_RB: {
		COPY_PAYLOAD(struct gl_payload_framebuffer_rb, value);
		int check_err = renderer->deferred_native_texture_count > 0 ||
			fbo_has_tracked_attachment(
				renderer, value.target, value.attachment);
		if (check_err)
			save_pending_guest_errors(renderer);
		renderer->gl.glFramebufferRenderbuffer(
			value.target, value.attachment,
			value.rb_target, value.rb_id);
		GLenum fb_err = check_err ? take_internal_gl_error(renderer) : 0;
		if (fb_err == 0)
			track_fbo_texture_attachment(
				renderer, value.target, value.attachment, 0);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_RENDERBUFFER_STORAGE: {
		COPY_PAYLOAD(struct gl_payload_renderbuffer_storage, value);
		renderer->gl.glRenderbufferStorage(
			value.target, value.internalformat,
			value.width, value.height);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CHECK_FRAMEBUFFER: {
		COPY_PAYLOAD(struct gl_payload_enable, value);
		return reply_value(
			job, renderer->gl.glCheckFramebufferStatus(value.cap));
	}
	case GL_OP_GL_GENERATE_MIPMAP: {
		COPY_PAYLOAD(struct gl_payload_1u, value);
		GLuint texture = renderer_bound_texture(renderer, value.v);
		if (texture &&
		    texture_storage_has_native_bc(renderer, value.v, texture, 1))
			(void)demote_native_bc_texture_to_rgba(
				renderer, value.v, texture);
		renderer->gl.glGenerateMipmap(value.v);
		mark_generated_mip_levels_defined(renderer, value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_READ_BUFFER: {
		COPY_PAYLOAD(struct gl_payload_1u, value);
		renderer->gl.glReadBuffer(value.v);
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_INVALIDATE_FB: {
		COPY_PAYLOAD(struct gl_payload_invalidate_fb, value);
		size_t bytes = 0;
		if (multiply_size(value.count, sizeof(GLenum), &bytes) != 0)
			return -1;
		REQUIRE_BYTES(sizeof(value) + bytes);
		renderer->gl.glInvalidateFramebuffer(
			value.target, (GLsizei)value.count,
			(const GLenum *)(const void *)(payload + sizeof(value)));
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_CLEAR_BUFFER_FV: {
		COPY_PAYLOAD(struct gl_payload_clear_buffer_fv, value);
		size_t value_count =
			value.buffer == 0x1801u /* GL_DEPTH */ ? 1u : 4u;
		REQUIRE_BYTES(sizeof(value) + value_count * sizeof(GLfloat));
		renderer->gl.glClearBufferfv(
			value.buffer, value.drawbuffer,
			(const GLfloat *)(const void *)(payload + sizeof(value)));
		REPLY_OK_IF_SYNC();
	}
	case GL_OP_GL_BLIT_FRAMEBUFFER: {
		COPY_PAYLOAD(struct gl_payload_blit_framebuffer, value);
		renderer->gl.glBlitFramebuffer(
			value.srcX0, value.srcY0, value.srcX1, value.srcY1,
			value.dstX0, value.dstY0, value.dstX1, value.dstY1,
			value.mask, value.filter);
		REPLY_OK_IF_SYNC();
	}
	default:
		return synchronous
			? reply_error(job, "unsupported graphics command") : -1;
	}
}

#undef COPY_PAYLOAD
#undef REQUIRE_BYTES
#undef REPLY_OK_IF_SYNC

static int execute_submission(
	kiki_gl_renderer_t *renderer, kiki_gl_job_t *job)
{
	if (job->page_flip_fallback && job->required_submitted_present &&
	    submitted_present_pending(
		    renderer, job->required_submitted_present))
		return 0;
	if (job->page_flip_fallback && job->required_submitted_present &&
	    !submitted_present_requires_fallback(
		    renderer, job->required_submitted_present))
		return 0;
	size_t offset = 0;
	int result = 0;
	while (offset < job->command_bytes) {
		if (job->command_bytes - offset < sizeof(struct gl_msg_header))
			return -1;
		struct gl_msg_header header;
		memcpy(&header, job->commands + offset, sizeof(header));
		offset += sizeof(header);
		if (header.payload_len > job->command_bytes - offset)
			return -1;
		if (renderer->op_profile) {
			uint32_t slot = header.op < KIKI_GL_OP_PROFILE_SLOTS
				? header.op : KIKI_GL_OP_PROFILE_SLOTS - 1u;
			renderer->op_profile->commands[slot]++;
			renderer->op_profile->bytes[slot] += header.payload_len;
		}
		kiki_gl_timing_t *timing = NULL;
		if (renderer->work_profile) {
			if (header.op == GL_OP_GL_PRESENT)
				timing = &renderer->work.capture;
			else if (header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO ||
			         header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO_STREAM)
				timing = &renderer->work.upload;
		}
		uint64_t phase_started = timing ? monotonic_microseconds() : 0;
		if (execute_command(
		        renderer, job, header.op, header.flags,
		        job->commands + offset, header.payload_len) != 0)
			result = -1;
		if (timing)
			record_timing(timing, monotonic_microseconds() - phase_started);
		offset += header.payload_len;
		atomic_fetch_add_explicit(
			&renderer->processed_commands, 1, memory_order_relaxed);
	}
	return result;
}

static kiki_gl_job_t *take_job(kiki_gl_renderer_t *renderer)
{
	host_mutex_lock(&renderer->lock);
	while (!renderer->queue_head && !renderer->stopping &&
	       atomic_load_explicit(&renderer->display_share_sync_gen,
	           memory_order_acquire) == renderer->applied_display_share_gen) {
		int need_drain = renderer->drain_captures_request_gen >
			renderer->drain_captures_applied_gen;
		uint64_t target_drain = renderer->drain_captures_request_gen;
		if (need_drain || renderer->secondary_capture_pbo_count > 0u) {
			host_mutex_unlock(&renderer->lock);
			if (need_drain) {
				(void)drain_capture_pbo(renderer);
				(void)drain_secondary_capture_pbo(renderer);
			} else {
				poll_secondary_capture_pbos(renderer);
			}
			host_mutex_lock(&renderer->lock);
			if (need_drain) {
				renderer->drain_captures_applied_gen = target_drain;
				if (renderer->client_waiters)
					host_cond_broadcast(&renderer->client_cond);
			}
			if (renderer->queue_head || renderer->stopping ||
			    atomic_load_explicit(&renderer->display_share_sync_gen,
			        memory_order_acquire) != renderer->applied_display_share_gen)
				break;
		}
#if defined(__linux__) || defined(__APPLE__)
		if (renderer->pending_video_blit_count > 0u) {
			host_mutex_unlock(&renderer->lock);
			reap_pending_video_blits(renderer, 0);
			host_mutex_lock(&renderer->lock);
			if (renderer->queue_head || renderer->stopping ||
			    atomic_load_explicit(&renderer->display_share_sync_gen,
			        memory_order_acquire) != renderer->applied_display_share_gen)
				break;
		}
		uint32_t wait_ms =
			(renderer->pending_video_blit_count > 0u ||
			 renderer->secondary_capture_pbo_count > 0u) ? 2u : 100u;
#else
		uint32_t wait_ms =
			renderer->secondary_capture_pbo_count > 0u ? 2u : 100u;
#endif
		renderer->worker_waiting = 1;
		(void)host_cond_timedwait(
			&renderer->worker_cond, &renderer->lock, wait_ms);
		renderer->worker_waiting = 0;
	}
	kiki_gl_job_t *job = renderer->queue_head;
	if (job) {
		renderer->queue_head = job->next;
		if (!renderer->queue_head)
			renderer->queue_tail = NULL;
		renderer->queued_jobs--;
		renderer->queued_bytes -= job->command_bytes;
		renderer->worker_busy = 1;
		job->next = NULL;
		if (renderer->queue_full_waiters)
			host_cond_broadcast(&renderer->client_cond);
	}
	host_mutex_unlock(&renderer->lock);
	return job;
}

static void release_retained_video_views(
	kiki_gl_renderer_t *renderer, kiki_gl_job_t *job)
{
	if (!job || !job->retained_video_views)
		return;
	for (size_t index = 0; index < job->retained_video_count; ++index)
		kiki_video_manager_unlock_frame(
			renderer->config.video_manager,
			&job->retained_video_views[index]);
	free(job->retained_video_views);
	job->retained_video_views = NULL;
	job->retained_video_count = 0;
	job->retained_video_cursor = 0;
}

static void renderer_thread(void *argument)
{
	kiki_gl_renderer_t *renderer = (kiki_gl_renderer_t *)argument;
	int initialized = initialize_context(renderer) == 0;
	host_mutex_lock(&renderer->lock);
	renderer->initialized = initialized;
	renderer->starting = 0;
	if (renderer->client_waiters)
		host_cond_broadcast(&renderer->client_cond);
	host_mutex_unlock(&renderer->lock);
	if (!initialized) {
		close_context(renderer);
		return;
	}

	for (;;) {
		uint64_t idle_started = renderer->work_profile
			? monotonic_microseconds() : 0;
		if (renderer->work_profile && !renderer->work.started_us)
			renderer->work.started_us = idle_started;
		kiki_gl_job_t *job = take_job(renderer);
		if (atomic_load_explicit(&renderer->display_share_sync_gen,
		        memory_order_acquire) != renderer->applied_display_share_gen)
			apply_display_shared_change(renderer);
		uint64_t work_started = renderer->work_profile
			? monotonic_microseconds() : 0;
		if (renderer->work_profile)
			record_timing(&renderer->work.idle, work_started - idle_started);
		if (!job) {
			host_mutex_lock(&renderer->lock);
			int done = renderer->stopping && !renderer->queue_head;
			host_mutex_unlock(&renderer->lock);
			if (done)
				break;
			continue;
		}
		if (renderer->work_profile) {
			record_timing(&renderer->work.queue, work_started - job->enqueued_us);
			record_timing(&renderer->work.admission, job->admission_us);
			if (job->queue_depth > renderer->work_queue_depth_max)
				renderer->work_queue_depth_max = job->queue_depth;
		}
		job->result = execute_submission(renderer, job);
		release_retained_video_views(renderer, job);
		if (renderer->work_profile) {
			uint64_t finished = monotonic_microseconds();
			record_timing(&renderer->work.replay, finished - work_started);
			log_work_profile(renderer, 0);
		}
		if (job->result != 0)
			renderer_record_replay_error(
				renderer, "graphics command replay failed");
		if (job->synchronous) {
			host_mutex_lock(&renderer->lock);
			job->done = 1;
			renderer->worker_busy = 0;
			if (renderer->client_waiters)
				host_cond_broadcast(&renderer->client_cond);
			host_mutex_unlock(&renderer->lock);
		} else {
			free(job->commands);
			free(job->reply);
			free(job);
			host_mutex_lock(&renderer->lock);
			renderer->worker_busy = 0;
			if (renderer->client_waiters && !renderer->queue_head)
				host_cond_broadcast(&renderer->client_cond);
			host_mutex_unlock(&renderer->lock);
		}
	}
	release_all_native_video_images(renderer);
	GL_DAEMON_LOG(
		"[daemon]",
		"shutdown signal; releasing EGL/GL resources\n");
	close_context(renderer);
	log_work_profile(renderer, 1);
}

static int validate_submission(
	const uint8_t *commands, size_t command_bytes, int *synchronous)
{
	if (!commands || !command_bytes ||
	    command_bytes > KIKI_GL_MAX_SUBMISSION_BYTES)
		return -1;
	size_t offset = 0;
	int sync = 0;
	size_t command_count = 0;
	while (offset < command_bytes) {
		if (command_bytes - offset < sizeof(struct gl_msg_header))
			return -1;
		struct gl_msg_header header;
		memcpy(&header, commands + offset, sizeof(header));
		offset += sizeof(header);
		if (header.payload_len > command_bytes - offset)
			return -1;
		sync |= (header.flags & GL_FLAG_SYNC) != 0;
		offset += header.payload_len;
		command_count++;
	}
	if (sync && command_count != 1u)
		return -1;
	*synchronous = sync;
	return 0;
}

static int retain_submission_video_frames(
	kiki_gl_renderer_t *renderer, kiki_gl_job_t *job)
{
	size_t offset = 0;
	size_t count = 0;
	while (offset < job->command_bytes) {
		struct gl_msg_header header;
		memcpy(&header, job->commands + offset, sizeof(header));
		offset += sizeof(header);
		if (header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO ||
		    header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO_STREAM)
			count++;
		if (header.op == GL_OP_GL_PRESENT &&
		    header.payload_len >= sizeof(struct gl_payload_present))
			job->submitted_present_count++;
		offset += header.payload_len;
	}
	if (!count || !renderer->config.video_manager)
		return 0;
	job->retained_video_views =
		(kiki_video_frame_view_t *)calloc(
			count, sizeof(*job->retained_video_views));
	if (!job->retained_video_views)
		return -1;
	job->retained_video_count = count;

	offset = 0;
	size_t index = 0;
	while (offset < job->command_bytes) {
		struct gl_msg_header header;
		memcpy(&header, job->commands + offset, sizeof(header));
		offset += sizeof(header);
		if (header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO ||
		    header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO_STREAM) {
			struct gl_payload_tex_image_2d_video_stream request;
			memset(&request, 0, sizeof(request));
			int request_valid = 0;
			if (header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO_STREAM &&
			    header.payload_len >= sizeof(request)) {
				memcpy(&request, job->commands + offset, sizeof(request));
				request_valid = 1;
			} else if (header.op == GL_OP_GL_TEX_IMAGE_2D_VIDEO &&
			           header.payload_len >=
			           sizeof(struct gl_payload_tex_image_2d_video)) {
				struct gl_payload_tex_image_2d_video legacy;
				memcpy(&legacy, job->commands + offset, sizeof(legacy));
				request.target = legacy.target;
				request.internal_format = legacy.internal_format;
				request.requested_width = legacy.requested_width;
				request.requested_height = legacy.requested_height;
				request.format = legacy.format;
				request.type = legacy.type;
				request.token = legacy.token;
				request_valid = 1;
			}
			if (request_valid) {
				if (request.target == GL_TEXTURE_2D &&
				    request.requested_width > 0 &&
				    request.requested_height > 0 &&
				    (uint32_t)request.requested_width <= 4096u &&
				    (uint32_t)request.requested_height <= 2160u) {
					/* Pin while the guest's /dev/kiki-gl write is still
					 * in flight. eglDestroyImageKHR may release its
					 * sentinel as soon as that write returns. */
					kiki_video_status_t pin_status = lock_video_request(
						renderer, &request, &job->retained_video_views[index]);
					if (pin_status != KIKI_VIDEO_STATUS_OK)
						memset(
							&job->retained_video_views[index], 0,
							sizeof(job->retained_video_views[index]));
				}
			}
			index++;
		}
		offset += header.payload_len;
	}
	return 0;
}

static void reset_shadow_state(kiki_gl_renderer_t *renderer)
{
	/* Saved guest errors belong to the context that produced them. */
	renderer->pending_guest_error_head = 0;
	renderer->pending_guest_error_count = 0;
	renderer->unpack_alignment = 4;
	renderer->unpack_row_length = 0;
	renderer->unpack_skip_rows = 0;
	renderer->unpack_skip_pixels = 0;
	renderer->unpack_image_height = 0;
	renderer->unpack_skip_images = 0;
	renderer->pixel_pack_buffer = 0;
	renderer->pixel_unpack_buffer = 0;
	renderer->draw_framebuffer = 0;
	renderer->read_framebuffer = 0;
	renderer->last_scene_framebuffer = 0;
	renderer->fbo_tex_attachment_count = 0;
	renderer->deferred_native_texture_count = 0;
	renderer->fbo_attachment_tracking_uncertain = 0;
	renderer->active_texture_unit = 0;
	memset(renderer->bound_textures, 0, sizeof(renderer->bound_textures));
	texture_storage_reset(renderer);
	if (renderer->video_textures)
		memset(renderer->video_textures, 0,
			(size_t)renderer->video_texture_capacity *
				sizeof(*renderer->video_textures));
}

static void reset_run_statistics(kiki_gl_renderer_t *renderer)
{
	memset(&renderer->work, 0, sizeof(renderer->work));
	renderer->work_queue_depth_max = 0;
	memset(renderer->present_status, 0, sizeof(renderer->present_status));
	atomic_store_explicit(
		&renderer->submitted_batches, 0, memory_order_relaxed);
	atomic_store_explicit(
		&renderer->submitted_bytes, 0, memory_order_relaxed);
	atomic_store_explicit(
		&renderer->submitted_presents, 0, memory_order_relaxed);
	atomic_store_explicit(
		&renderer->processed_commands, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->presents, 0, memory_order_relaxed);
	atomic_store_explicit(
		&renderer->captured_frames, 0, memory_order_relaxed);
	atomic_store_explicit(
		&renderer->dropped_submissions, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->gl_errors, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->video_uploads, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->video_subimage_uploads, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->video_misses, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->native_bc_uploads, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->shader_cache_hits, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->shader_cache_misses, 0, memory_order_relaxed);
	atomic_store_explicit(&renderer->shader_cache_stores, 0, memory_order_relaxed);
	renderer->link_count = 0;
	renderer->link_ns_total = 0;
	atomic_store_explicit(&renderer->shared_gpu_presents, 0, memory_order_relaxed);
	atomic_store_explicit(
		&renderer->test_fail_next_capture_pbo_map, 0,
		memory_order_relaxed);
	atomic_store_explicit(
		&renderer->test_fail_next_capture_pbo_unmap, 0,
		memory_order_relaxed);
	atomic_store_explicit(&renderer->test_capture_poll_timeouts, 0,
		memory_order_relaxed);
	renderer->main_presents = 0;
	renderer->window_presents = 0;
	renderer->present_last_us = monotonic_microseconds();
	renderer->present_last_count = 0;
}

int kiki_gl_renderer_create(
	const kiki_gl_renderer_config_t *config,
	kiki_gl_renderer_t **out_renderer)
{
	if (!config || !out_renderer || !config->width || !config->height)
		return -1;
	if ((config->acquire_rgb24 != NULL) != (config->finish_rgb24 != NULL) ||
	    (config->acquire_secondary_rgb24 != NULL) !=
	    (config->finish_secondary_rgb24 != NULL))
		return -1;
	*out_renderer = NULL;
	kiki_gl_renderer_t *renderer =
		(kiki_gl_renderer_t *)calloc(1, sizeof(*renderer));
	if (!renderer)
		return -1;
	renderer->config = *config;
	renderer->config.shader_cache_dir = NULL;
	if (config->shader_cache_dir && config->shader_cache_dir[0]) {
		size_t dir_len = strlen(config->shader_cache_dir);
		renderer->shader_cache_dir = (char *)malloc(dir_len + 1u);
		if (!renderer->shader_cache_dir) {
			free(renderer);
			return -1;
		}
		memcpy(renderer->shader_cache_dir, config->shader_cache_dir,
			dir_len + 1u);
		renderer->config.shader_cache_dir = renderer->shader_cache_dir;
	}
	renderer->display = EGL_NO_DISPLAY;
	renderer->context = EGL_NO_CONTEXT;
	renderer->surface = EGL_NO_SURFACE;
	{
		const char *boot_trace = kiki_diagnostic_getenv("KIKI_BOOT_PRESENT_TRACE");
		atomic_init(
			&renderer->boot_present_trace,
			boot_trace && boot_trace[0] && strcmp(boot_trace, "0") != 0
				? 1 : 0);
	}
	renderer->video_request_trace =
		kiki_diagnostic_getenv("KIKI_GL_VIDEO_REQUEST_TRACE") != NULL;
	const char *work_profile = kiki_diagnostic_getenv("KIKI_GL_WORK_PROFILE");
	renderer->work_profile = !work_profile || strcmp(work_profile, "0") != 0;
	/* The op table is logged with the work profile; a failed allocation only
	 * leaves the diagnostic off. */
	if (renderer->work_profile && kiki_diagnostic_getenv("KIKI_GL_OP_PROFILE"))
		renderer->op_profile = (kiki_gl_op_profile_t *)calloc(
			1, sizeof(*renderer->op_profile));
#if defined(__linux__)
	renderer->video_context = EGL_NO_CONTEXT;
	renderer->video_surface = EGL_NO_SURFACE;
#endif
	reset_shadow_state(renderer);
	atomic_init(&renderer->submitted_batches, 0);
	atomic_init(&renderer->submitted_bytes, 0);
	atomic_init(&renderer->submitted_presents, 0);
	atomic_init(&renderer->processed_commands, 0);
	atomic_init(&renderer->presents, 0);
	atomic_init(&renderer->captured_frames, 0);
	atomic_init(&renderer->dropped_submissions, 0);
	atomic_init(&renderer->gl_errors, 0);
	atomic_init(&renderer->video_uploads, 0);
	atomic_init(&renderer->video_subimage_uploads, 0);
	atomic_init(&renderer->video_misses, 0);
	atomic_init(&renderer->native_bc_uploads, 0);
	atomic_init(&renderer->shader_cache_hits, 0);
	atomic_init(&renderer->shader_cache_misses, 0);
	atomic_init(&renderer->shader_cache_stores, 0);
	atomic_init(&renderer->shared_gpu_presents, 0);
	atomic_init(&renderer->display_share_sync_gen, 0);
	atomic_init(&renderer->capture_epoch, 1);
	atomic_init(&renderer->test_fail_next_capture_pbo_map, 0);
	atomic_init(&renderer->test_fail_next_capture_pbo_unmap, 0);
	atomic_init(&renderer->test_capture_poll_timeouts, 0);
	host_mutex_init(&renderer->display_share_api_lock);
	host_mutex_init(&renderer->lock);
	host_cond_init(&renderer->worker_cond);
	host_cond_init(&renderer->client_cond);
	renderer->synchronization_initialized = 1;
	*out_renderer = renderer;
	return 0;
}

void kiki_gl_renderer_set_boot_present_trace(
	kiki_gl_renderer_t *renderer, int enabled)
{
	if (!renderer)
		return;
	atomic_store_explicit(
		&renderer->boot_present_trace, enabled ? 1 : 0,
		memory_order_relaxed);
}

int kiki_gl_renderer_start(kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->synchronization_initialized)
		return -1;
	host_mutex_lock(&renderer->lock);
	if (renderer->thread || renderer->starting || renderer->initialized) {
		host_mutex_unlock(&renderer->lock);
		return -1;
	}
	renderer->starting = 1;
	renderer->failed = 0;
	renderer->stopping = 0;
	renderer->error[0] = '\0';
	reset_shadow_state(renderer);
	reset_run_statistics(renderer);
	host_mutex_unlock(&renderer->lock);
	host_thread_t *thread = host_thread_create(renderer_thread, renderer);
	if (!thread) {
		host_mutex_lock(&renderer->lock);
		renderer->starting = 0;
		if (renderer->client_waiters)
			host_cond_broadcast(&renderer->client_cond);
		host_mutex_unlock(&renderer->lock);
		renderer_fail(renderer, "could not create the graphics render thread");
		return -1;
	}
	host_mutex_lock(&renderer->lock);
	renderer->thread = thread;
	renderer->client_waiters++;
	while (renderer->starting && !renderer->failed)
		(void)host_cond_timedwait(
			&renderer->client_cond, &renderer->lock, 100u);
	renderer->client_waiters--;
	int result = renderer->initialized && !renderer->failed ? 0 : -1;
	host_mutex_unlock(&renderer->lock);
	if (result != 0)
		kiki_gl_renderer_stop(renderer);
	return result;
}

void kiki_gl_renderer_stop(kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->synchronization_initialized)
		return;
	host_mutex_lock(&renderer->lock);
	host_thread_t *thread = renderer->thread;
	renderer->stopping = 1;
	if (renderer->worker_waiting)
		host_cond_signal(&renderer->worker_cond);
	if (renderer->client_waiters)
		host_cond_broadcast(&renderer->client_cond);
	host_mutex_unlock(&renderer->lock);
	if (thread)
		host_thread_join(thread);
	close_modules(renderer);
	host_mutex_lock(&renderer->lock);
	if (renderer->thread == thread)
		renderer->thread = NULL;
	renderer->initialized = 0;
	renderer->starting = 0;
	kiki_gl_job_t *job = renderer->queue_head;
	renderer->queue_head = renderer->queue_tail = NULL;
	renderer->queued_jobs = renderer->queued_bytes = 0;
	while (job) {
		kiki_gl_job_t *next = job->next;
		job->result = -1;
		job->done = 1;
		release_retained_video_views(renderer, job);
		if (!job->synchronous) {
			free(job->commands);
			free(job->reply);
			free(job);
		}
		job = next;
	}
	if (renderer->client_waiters)
		host_cond_broadcast(&renderer->client_cond);
	host_mutex_unlock(&renderer->lock);
}

void kiki_gl_renderer_destroy(kiki_gl_renderer_t *renderer)
{
	if (!renderer)
		return;
	kiki_gl_renderer_stop(renderer);
	for (uint32_t d = 0u; d < KIKI_GL_DISPLAY_COUNT; ++d) {
		if (renderer->shared_displays[d].desired) {
			kiki_display_d3d11_release(renderer->shared_displays[d].desired);
			renderer->shared_displays[d].desired = NULL;
		}
	}
	free(renderer->capture_rgba);
	free(renderer->capture_rgb);
	free(renderer->secondary_rgba);
	free(renderer->secondary_rgb);
	free(renderer->video_textures);
	free(renderer->fbo_tex_attachments);
	free(renderer->deferred_native_textures);
	free(renderer->video_scale_scratch);
	free(renderer->video_scale_row_cache);
	free(renderer->op_profile);
	free(renderer->shader_cache_dir);
	if (renderer->synchronization_initialized) {
		host_cond_destroy(&renderer->client_cond);
		host_cond_destroy(&renderer->worker_cond);
		host_mutex_destroy(&renderer->lock);
		host_mutex_destroy(&renderer->display_share_api_lock);
	}
	free(renderer);
}

static int renderer_submit(
	kiki_gl_renderer_t *renderer,
	const void *commands, size_t command_bytes,
	uint8_t **reply, size_t *reply_bytes,
	uint64_t *last_submitted_present,
	int page_flip_fallback, uint64_t required_submitted_present,
	uint8_t *owned)
{
	if (!renderer || !reply || !reply_bytes) {
		free(owned);
		return -1;
	}
	*reply = NULL;
	*reply_bytes = 0;
	if (last_submitted_present)
		*last_submitted_present = 0;
	int synchronous = 0;
	if (validate_submission(
	        (const uint8_t *)commands, command_bytes, &synchronous) != 0) {
		free(owned);
		return -1;
	}
	kiki_gl_job_t *job = (kiki_gl_job_t *)calloc(1, sizeof(*job));
	if (!job) {
		free(owned);
		return -1;
	}
	if (!owned) {
		owned = malloc(command_bytes);
		if (!owned) { free(job); return -1; }
		memcpy(owned, commands, command_bytes);
	}
	job->commands = owned;
	job->command_bytes = command_bytes;
	job->synchronous = synchronous;
	job->page_flip_fallback = page_flip_fallback;
	job->required_submitted_present = required_submitted_present;
	if (retain_submission_video_frames(renderer, job) != 0) {
		free(job->commands);
		free(job);
		return -1;
	}
	/* The synthetic page-flip fallback contains GL_PRESENT framing so it can
	 * reuse normal capture replay, but it is not a guest-submitted present and
	 * must not advance the ordering sequence that decides whether it runs. */
	if (page_flip_fallback)
		job->submitted_present_count = 0;

	uint64_t admission_started = renderer->work_profile
		? monotonic_microseconds() : 0;
	host_mutex_lock(&renderer->lock);
	if (!renderer->failed && !renderer->stopping &&
	    (renderer->queued_jobs >= KIKI_GL_MAX_QUEUED_JOBS ||
	     renderer->queued_bytes + command_bytes > KIKI_GL_MAX_QUEUED_BYTES)) {
		renderer->queue_full_waiters++;
		renderer->client_waiters++;
		while (!renderer->failed && !renderer->stopping &&
		       (renderer->queued_jobs >= KIKI_GL_MAX_QUEUED_JOBS ||
		        renderer->queued_bytes + command_bytes > KIKI_GL_MAX_QUEUED_BYTES))
			(void)host_cond_timedwait(
				&renderer->client_cond, &renderer->lock, 100u);
		renderer->queue_full_waiters--;
		renderer->client_waiters--;
	}
	if (renderer->failed || renderer->stopping || !renderer->initialized) {
		atomic_fetch_add_explicit(
			&renderer->dropped_submissions, 1, memory_order_relaxed);
		host_mutex_unlock(&renderer->lock);
		release_retained_video_views(renderer, job);
		free(job->commands);
		free(job);
		return -1;
	}
	if (renderer->work_profile) {
		job->enqueued_us = monotonic_microseconds();
		job->admission_us = job->enqueued_us - admission_started;
		job->queue_depth = renderer->queued_jobs + 1u;
	}
	job->capture_epoch = atomic_load_explicit(
		&renderer->capture_epoch, memory_order_acquire);
	if (renderer->queue_tail)
		renderer->queue_tail->next = job;
	else
		renderer->queue_head = job;
	renderer->queue_tail = job;
	renderer->queued_jobs++;
	renderer->queued_bytes += command_bytes;
	atomic_fetch_add_explicit(
		&renderer->submitted_batches, 1, memory_order_relaxed);
	atomic_fetch_add_explicit(
		&renderer->submitted_bytes, command_bytes, memory_order_relaxed);
	if (!page_flip_fallback && job->submitted_present_count) {
		uint64_t previous_submitted_presents =
			atomic_fetch_add_explicit(
				&renderer->submitted_presents,
				job->submitted_present_count,
				memory_order_relaxed);
		job->first_submitted_present = previous_submitted_presents + 1u;
		if (last_submitted_present)
			*last_submitted_present =
				job->first_submitted_present +
				job->submitted_present_count - 1u;
	}
	if (renderer->worker_waiting)
		host_cond_signal(&renderer->worker_cond);
	if (!synchronous) {
		host_mutex_unlock(&renderer->lock);
		return 0;
	}
	/* Once linked, the submitter owns a synchronous job until the renderer
	 * marks it done. A fatal-state notification alone does not unlink it;
	 * freeing on `failed` here would leave the queue pointing at dead memory. */
	renderer->client_waiters++;
	while (!job->done)
		(void)host_cond_timedwait(
			&renderer->client_cond, &renderer->lock, 100u);
	renderer->client_waiters--;
	int result = job->result;
	*reply = job->reply;
	*reply_bytes = job->reply_bytes;
	job->reply = NULL;
	host_mutex_unlock(&renderer->lock);
	release_retained_video_views(renderer, job);
	free(job->commands);
	free(job->reply);
	free(job);
	return result;
}

int kiki_gl_renderer_submit(
	kiki_gl_renderer_t *renderer,
	const void *commands, size_t command_bytes,
	uint8_t **reply, size_t *reply_bytes)
{
	return renderer_submit(
		renderer, commands, command_bytes, reply, reply_bytes,
		NULL, 0, 0, NULL);
}

int kiki_gl_renderer_submit_owned(
	kiki_gl_renderer_t *renderer,
	uint8_t *commands, size_t command_bytes,
	uint8_t **reply, size_t *reply_bytes,
	uint64_t *last_submitted_present)
{
	return renderer_submit(
		renderer, commands, command_bytes, reply, reply_bytes,
		last_submitted_present, 0, 0, commands);
}

int kiki_gl_renderer_request_page_flip_present(
	kiki_gl_renderer_t *renderer, uint64_t required_submitted_present)
{
	if (!renderer)
		return -1;
	struct {
		struct gl_msg_header header;
		struct gl_payload_present present;
	} command = {
		.header = {
			GL_OP_GL_PRESENT, 0, sizeof(struct gl_payload_present),
		},
		.present = {
			0,
			(int32_t)renderer->config.width,
			(int32_t)renderer->config.height,
			GL_PRESENT_FLAG_NO_YFLIP |
				GL_PRESENT_FLAG_LATEST_SCENE,
		},
	};
	uint8_t *reply = NULL;
	size_t reply_bytes = 0;
	int result = renderer_submit(
		renderer, &command, sizeof(command), &reply, &reply_bytes,
		NULL, 1, required_submitted_present, NULL);
	free(reply);
	return result == 0 && reply_bytes == 0 ? 0 : -1;
}

const char *kiki_gl_renderer_last_error(
	const kiki_gl_renderer_t *renderer)
{
	if (!renderer)
		return "";
	kiki_gl_renderer_t *mutable_renderer =
		(kiki_gl_renderer_t *)renderer;
	host_mutex_lock(&mutable_renderer->lock);
	snprintf(kiki_gl_error_snapshot, sizeof(kiki_gl_error_snapshot), "%s",
	         renderer->error);
	host_mutex_unlock(&mutable_renderer->lock);
	return kiki_gl_error_snapshot;
}

uint64_t kiki_gl_renderer_error_count(
	const kiki_gl_renderer_t *renderer)
{
	return renderer ? atomic_load_explicit(
		&renderer->gl_errors, memory_order_acquire) : 0;
}

void kiki_gl_renderer_get_stats(
	const kiki_gl_renderer_t *renderer,
	kiki_gl_renderer_stats_t *stats)
{
	if (!stats)
		return;
	memset(stats, 0, sizeof(*stats));
	if (!renderer)
		return;
	stats->submitted_batches = atomic_load_explicit(
		&renderer->submitted_batches, memory_order_relaxed);
	stats->submitted_bytes = atomic_load_explicit(
		&renderer->submitted_bytes, memory_order_relaxed);
	stats->submitted_presents = atomic_load_explicit(
		&renderer->submitted_presents, memory_order_relaxed);
	stats->processed_commands = atomic_load_explicit(
		&renderer->processed_commands, memory_order_relaxed);
	stats->presents = atomic_load_explicit(
		&renderer->presents, memory_order_relaxed);
	stats->captured_frames = atomic_load_explicit(
		&renderer->captured_frames, memory_order_relaxed);
	stats->dropped_submissions = atomic_load_explicit(
		&renderer->dropped_submissions, memory_order_relaxed);
	stats->gl_errors = kiki_gl_renderer_error_count(renderer);
	stats->video_uploads = atomic_load_explicit(
		&renderer->video_uploads, memory_order_relaxed);
	stats->video_subimage_uploads = atomic_load_explicit(
		&renderer->video_subimage_uploads, memory_order_relaxed);
	stats->video_misses = atomic_load_explicit(
		&renderer->video_misses, memory_order_relaxed);
	stats->native_bc_uploads = atomic_load_explicit(
		&renderer->native_bc_uploads, memory_order_relaxed);
	stats->shader_cache_hits = atomic_load_explicit(
		&renderer->shader_cache_hits, memory_order_relaxed);
	stats->shader_cache_misses = atomic_load_explicit(
		&renderer->shader_cache_misses, memory_order_relaxed);
	stats->shader_cache_stores = atomic_load_explicit(
		&renderer->shader_cache_stores, memory_order_relaxed);
	stats->shared_gpu_presents = atomic_load_explicit(
		&renderer->shared_gpu_presents, memory_order_relaxed);
}

void *kiki_gl_renderer_get_d3d11_device(kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->synchronization_initialized)
		return NULL;
	host_mutex_lock(&renderer->lock);
	void *dev = (renderer->initialized && !renderer->stopping &&
	             !renderer->failed && renderer->d3d11_display_share_supported)
		? renderer->d3d11_device : NULL;
	if (dev)
		kiki_display_d3d11_retain_device(dev);
	host_mutex_unlock(&renderer->lock);
	return dev;
}

int kiki_gl_renderer_set_display_shared_for_index(
	kiki_gl_renderer_t *renderer, uint32_t display_index,
	struct kiki_display_d3d11 *shared)
{
	if (!renderer || !renderer->synchronization_initialized ||
	    display_index >= KIKI_GL_DISPLAY_COUNT)
		return -1;
	host_mutex_lock(&renderer->display_share_api_lock);
	host_mutex_lock(&renderer->lock);
	if (shared && (!renderer->initialized || renderer->stopping ||
	               renderer->failed || !renderer->d3d11_display_share_supported)) {
		host_mutex_unlock(&renderer->lock);
		host_mutex_unlock(&renderer->display_share_api_lock);
		return -1;
	}
	kiki_gl_shared_display_t *sd = &renderer->shared_displays[display_index];
	if (shared)
		kiki_display_d3d11_retain(shared);
	kiki_display_d3d11_t *previous = sd->desired;
	sd->desired = shared;
	uint64_t target_gen = ++sd->sync_gen;
	atomic_fetch_add_explicit(
		&renderer->display_share_sync_gen, 1u, memory_order_acq_rel);
	if (renderer->worker_waiting)
		host_cond_signal(&renderer->worker_cond);
	int ok = 1;
	kiki_display_d3d11_t *to_release = previous;
	if (renderer->thread && renderer->initialized && !renderer->stopping &&
	    !renderer->failed) {
		renderer->client_waiters++;
		while (sd->applied_gen < target_gen &&
		       renderer->initialized && !renderer->stopping && !renderer->failed)
			(void)host_cond_timedwait(
				&renderer->client_cond, &renderer->lock, 50u);
		renderer->client_waiters--;
		ok = (sd->applied_gen >= target_gen && sd->last_ok) ? 1 : 0;
		if (shared && !ok && sd->desired == shared) {
			/* Keep the previously active shared target intact on failed replacement. */
			sd->desired = previous;
			to_release = shared;
		}
	} else if (shared) {
		sd->desired = previous;
		to_release = shared;
		ok = 0;
	}
	host_mutex_unlock(&renderer->lock);
	host_mutex_unlock(&renderer->display_share_api_lock);
	if (to_release)
		kiki_display_d3d11_release(to_release);
	return ok ? 0 : -1;
}

int kiki_gl_renderer_set_display_shared(
	kiki_gl_renderer_t *renderer, struct kiki_display_d3d11 *shared)
{
	return kiki_gl_renderer_set_display_shared_for_index(renderer, 0u, shared);
}

void kiki_gl_renderer_drain(kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->synchronization_initialized)
		return;
	host_mutex_lock(&renderer->lock);
	if (renderer->thread && renderer->initialized && !renderer->stopping &&
	    !renderer->failed) {
		uint64_t target_drain = ++renderer->drain_captures_request_gen;
		if (renderer->worker_waiting)
			host_cond_signal(&renderer->worker_cond);
		renderer->client_waiters++;
		while ((renderer->queue_head || renderer->worker_busy ||
		        renderer->drain_captures_applied_gen < target_drain) &&
		       renderer->initialized && !renderer->stopping &&
		       !renderer->failed)
			(void)host_cond_timedwait(
				&renderer->client_cond, &renderer->lock, 50u);
		renderer->client_waiters--;
	}
	host_mutex_unlock(&renderer->lock);
}

void kiki_gl_renderer_discard_captures(kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->synchronization_initialized)
		return;
	host_mutex_lock(&renderer->lock);
	atomic_fetch_add_explicit(
		&renderer->capture_epoch, 1u, memory_order_acq_rel);
	host_mutex_unlock(&renderer->lock);
	kiki_gl_renderer_drain(renderer);
}

void kiki_gl_renderer_get_bc_caps(
	const kiki_gl_renderer_t *renderer,
	int *has_dxt1, int *has_dxt5)
{
	if (has_dxt1)
		*has_dxt1 = renderer ? renderer->has_s3tc_dxt1 : 0;
	if (has_dxt5)
		*has_dxt5 = renderer ? renderer->has_s3tc_dxt5 : 0;
}

int kiki_gl_renderer_test_fail_next_capture_pbo_map(
	kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->gl.glMapBufferRange ||
	    !renderer->gl.glUnmapBuffer || !renderer->gl.glFenceSync ||
	    !renderer->gl.glClientWaitSync || !renderer->gl.glDeleteSync)
		return 0;
	atomic_store_explicit(
		&renderer->test_fail_next_capture_pbo_map, 1,
		memory_order_relaxed);
	return 1;
}

int kiki_gl_renderer_test_fail_next_capture_pbo_unmap(
	kiki_gl_renderer_t *renderer)
{
	if (!renderer || !renderer->gl.glMapBufferRange ||
	    !renderer->gl.glUnmapBuffer || !renderer->gl.glFenceSync ||
	    !renderer->gl.glClientWaitSync || !renderer->gl.glDeleteSync)
		return 0;
	atomic_store_explicit(
		&renderer->test_fail_next_capture_pbo_unmap, 1,
		memory_order_relaxed);
	return 1;
}

int kiki_gl_renderer_test_delay_capture_polls(
	kiki_gl_renderer_t *renderer, unsigned polls)
{
	if (!renderer || !renderer->gl.glMapBufferRange ||
	    !renderer->gl.glUnmapBuffer || !renderer->gl.glFenceSync ||
	    !renderer->gl.glClientWaitSync || !renderer->gl.glDeleteSync)
		return 0;
	atomic_store_explicit(&renderer->test_capture_poll_timeouts, polls,
		memory_order_relaxed);
	return 1;
}
