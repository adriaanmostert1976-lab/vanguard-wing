#include "gl_loader.h"
#include "platform.h"

namespace vw::gl {

PFNGLGENVERTEXARRAYSPROC GenVertexArrays = nullptr;
PFNGLDELETEVERTEXARRAYSPROC DeleteVertexArrays = nullptr;
PFNGLBINDVERTEXARRAYPROC BindVertexArray = nullptr;
PFNGLGENBUFFERSPROC GenBuffers = nullptr;
PFNGLDELETEBUFFERSPROC DeleteBuffers = nullptr;
PFNGLBINDBUFFERPROC BindBuffer = nullptr;
PFNGLBUFFERDATAPROC BufferData = nullptr;
PFNGLBUFFERSUBDATAPROC BufferSubData = nullptr;
PFNGLBINDBUFFERBASEPROC BindBufferBase = nullptr;
PFNGLENABLEVERTEXATTRIBARRAYPROC EnableVertexAttribArray = nullptr;
PFNGLVERTEXATTRIBPOINTERPROC VertexAttribPointer = nullptr;
PFNGLVERTEXATTRIBDIVISORPROC VertexAttribDivisor = nullptr;
PFNGLCREATESHADERPROC CreateShader = nullptr;
PFNGLDELETESHADERPROC DeleteShader = nullptr;
PFNGLSHADERSOURCEPROC ShaderSource = nullptr;
PFNGLCOMPILESHADERPROC CompileShader = nullptr;
PFNGLGETSHADERIVPROC GetShaderiv = nullptr;
PFNGLGETSHADERINFOLOGPROC GetShaderInfoLog = nullptr;
PFNGLCREATEPROGRAMPROC CreateProgram = nullptr;
PFNGLDELETEPROGRAMPROC DeleteProgram = nullptr;
PFNGLATTACHSHADERPROC AttachShader = nullptr;
PFNGLLINKPROGRAMPROC LinkProgram = nullptr;
PFNGLUSEPROGRAMPROC UseProgram = nullptr;
PFNGLGETPROGRAMIVPROC GetProgramiv = nullptr;
PFNGLGETPROGRAMINFOLOGPROC GetProgramInfoLog = nullptr;
PFNGLGETUNIFORMLOCATIONPROC GetUniformLocation = nullptr;
PFNGLGETUNIFORMBLOCKINDEXPROC GetUniformBlockIndex = nullptr;
PFNGLUNIFORMBLOCKBINDINGPROC UniformBlockBinding = nullptr;
PFNGLUNIFORM1IPROC Uniform1i = nullptr;
PFNGLUNIFORM1FPROC Uniform1f = nullptr;
PFNGLUNIFORM2FPROC Uniform2f = nullptr;
PFNGLUNIFORM3FPROC Uniform3f = nullptr;
PFNGLUNIFORM4FPROC Uniform4f = nullptr;
PFNGLUNIFORMMATRIX4FVPROC UniformMatrix4fv = nullptr;
PFNGLACTIVETEXTUREPROC ActiveTexture = nullptr;
PFNGLGENFRAMEBUFFERSPROC GenFramebuffers = nullptr;
PFNGLDELETEFRAMEBUFFERSPROC DeleteFramebuffers = nullptr;
PFNGLBINDFRAMEBUFFERPROC BindFramebuffer = nullptr;
PFNGLFRAMEBUFFERTEXTURE2DPROC FramebufferTexture2D = nullptr;
PFNGLCHECKFRAMEBUFFERSTATUSPROC CheckFramebufferStatus = nullptr;
PFNGLBLITFRAMEBUFFERPROC BlitFramebuffer = nullptr;
PFNGLGENRENDERBUFFERSPROC GenRenderbuffers = nullptr;
PFNGLDELETERENDERBUFFERSPROC DeleteRenderbuffers = nullptr;
PFNGLBINDRENDERBUFFERPROC BindRenderbuffer = nullptr;
PFNGLRENDERBUFFERSTORAGEPROC RenderbufferStorage = nullptr;
PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC RenderbufferStorageMultisample = nullptr;
PFNGLFRAMEBUFFERRENDERBUFFERPROC FramebufferRenderbuffer = nullptr;
PFNGLTEXIMAGE2DMULTISAMPLEPROC TexImage2DMultisample = nullptr;
PFNGLBLENDEQUATIONPROC BlendEquation = nullptr;
PFNGLBLENDFUNCSEPARATEPROC BlendFuncSeparate = nullptr;
PFNGLGENERATEMIPMAPPROC GenerateMipmap = nullptr;
PFNGLDRAWARRAYSINSTANCEDPROC DrawArraysInstanced = nullptr;
PFNGLDRAWELEMENTSINSTANCEDPROC DrawElementsInstanced = nullptr;

template <typename T>
static bool loadOne(T& fn, const char* name, std::string& missing) {
    fn = reinterpret_cast<T>(PlatformWindow::getGLProcAddress(name));
    if (!fn) {
        if (!missing.empty()) missing += ", ";
        missing += name;
        return false;
    }
    return true;
}

bool loadGLFunctions(std::string& outError) {
    std::string missing;
    loadOne(GenVertexArrays, "glGenVertexArrays", missing);
    loadOne(DeleteVertexArrays, "glDeleteVertexArrays", missing);
    loadOne(BindVertexArray, "glBindVertexArray", missing);
    loadOne(GenBuffers, "glGenBuffers", missing);
    loadOne(DeleteBuffers, "glDeleteBuffers", missing);
    loadOne(BindBuffer, "glBindBuffer", missing);
    loadOne(BufferData, "glBufferData", missing);
    loadOne(BufferSubData, "glBufferSubData", missing);
    loadOne(BindBufferBase, "glBindBufferBase", missing);
    loadOne(EnableVertexAttribArray, "glEnableVertexAttribArray", missing);
    loadOne(VertexAttribPointer, "glVertexAttribPointer", missing);
    loadOne(VertexAttribDivisor, "glVertexAttribDivisor", missing);
    loadOne(CreateShader, "glCreateShader", missing);
    loadOne(DeleteShader, "glDeleteShader", missing);
    loadOne(ShaderSource, "glShaderSource", missing);
    loadOne(CompileShader, "glCompileShader", missing);
    loadOne(GetShaderiv, "glGetShaderiv", missing);
    loadOne(GetShaderInfoLog, "glGetShaderInfoLog", missing);
    loadOne(CreateProgram, "glCreateProgram", missing);
    loadOne(DeleteProgram, "glDeleteProgram", missing);
    loadOne(AttachShader, "glAttachShader", missing);
    loadOne(LinkProgram, "glLinkProgram", missing);
    loadOne(UseProgram, "glUseProgram", missing);
    loadOne(GetProgramiv, "glGetProgramiv", missing);
    loadOne(GetProgramInfoLog, "glGetProgramInfoLog", missing);
    loadOne(GetUniformLocation, "glGetUniformLocation", missing);
    loadOne(GetUniformBlockIndex, "glGetUniformBlockIndex", missing);
    loadOne(UniformBlockBinding, "glUniformBlockBinding", missing);
    loadOne(Uniform1i, "glUniform1i", missing);
    loadOne(Uniform1f, "glUniform1f", missing);
    loadOne(Uniform2f, "glUniform2f", missing);
    loadOne(Uniform3f, "glUniform3f", missing);
    loadOne(Uniform4f, "glUniform4f", missing);
    loadOne(UniformMatrix4fv, "glUniformMatrix4fv", missing);
    loadOne(ActiveTexture, "glActiveTexture", missing);
    loadOne(GenFramebuffers, "glGenFramebuffers", missing);
    loadOne(DeleteFramebuffers, "glDeleteFramebuffers", missing);
    loadOne(BindFramebuffer, "glBindFramebuffer", missing);
    loadOne(FramebufferTexture2D, "glFramebufferTexture2D", missing);
    loadOne(CheckFramebufferStatus, "glCheckFramebufferStatus", missing);
    loadOne(BlitFramebuffer, "glBlitFramebuffer", missing);
    loadOne(GenRenderbuffers, "glGenRenderbuffers", missing);
    loadOne(DeleteRenderbuffers, "glDeleteRenderbuffers", missing);
    loadOne(BindRenderbuffer, "glBindRenderbuffer", missing);
    loadOne(RenderbufferStorage, "glRenderbufferStorage", missing);
    loadOne(RenderbufferStorageMultisample, "glRenderbufferStorageMultisample", missing);
    loadOne(FramebufferRenderbuffer, "glFramebufferRenderbuffer", missing);
    loadOne(TexImage2DMultisample, "glTexImage2DMultisample", missing);
    loadOne(BlendEquation, "glBlendEquation", missing);
    loadOne(BlendFuncSeparate, "glBlendFuncSeparate", missing);
    loadOne(GenerateMipmap, "glGenerateMipmap", missing);
    loadOne(DrawArraysInstanced, "glDrawArraysInstanced", missing);
    loadOne(DrawElementsInstanced, "glDrawElementsInstanced", missing);

    if (!missing.empty()) {
        outError = "Missing OpenGL functions: " + missing;
        return false;
    }
    return true;
}

} // namespace vw::gl
