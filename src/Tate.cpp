// Tate prototype (lane th06Tate, not for merging as is): TH06_TATE=B|A|full draws the game into a 640x480
// framebuffer object, then composes it turned 90 degrees onto the window: the playfield scaled, the HUD rows
// cut from the same picture and placed around it. TH06_TATE_FLIP=1 turns the other way.
#include "Tate.hpp"
#include "Supervisor.hpp"
#include <SDL2/SDL.h>
#include <SDL2/SDL_opengl.h>
#include <cstdlib>
#include <cstring>

namespace
{
typedef void(APIENTRY *PGenFb)(GLsizei, GLuint *);
typedef void(APIENTRY *PBindFb)(GLenum, GLuint);
typedef void(APIENTRY *PFbTex)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef void(APIENTRY *PRbStore)(GLenum, GLenum, GLsizei, GLsizei);
typedef void(APIENTRY *PFbRb)(GLenum, GLenum, GLenum, GLuint);
typedef GLenum(APIENTRY *PCheck)(GLenum);
#define F(name, type) type name = (type)SDL_GL_GetProcAddress(#name)
#define G(name) decltype(&::name) name = (decltype(&::name))SDL_GL_GetProcAddress(#name)
struct Gl
{
    F(glGenFramebuffersEXT, PGenFb);
    F(glBindFramebufferEXT, PBindFb);
    F(glFramebufferTexture2DEXT, PFbTex);
    F(glGenRenderbuffersEXT, PGenFb);
    F(glBindRenderbufferEXT, PBindFb);
    F(glRenderbufferStorageEXT, PRbStore);
    F(glFramebufferRenderbufferEXT, PFbRb);
    F(glCheckFramebufferStatusEXT, PCheck);
    G(glGenTextures);
    G(glBindTexture);
    G(glTexImage2D);
    G(glTexParameteri);
    G(glTexEnvi);
    G(glPushAttrib);
    G(glPopAttrib);
    G(glMatrixMode);
    G(glPushMatrix);
    G(glPopMatrix);
    G(glLoadIdentity);
    G(glOrtho);
    G(glViewport);
    G(glDisable);
    G(glEnable);
    G(glClearColor);
    G(glClear);
    G(glColor4f);
    G(glBegin);
    G(glEnd);
    G(glTexCoord2f);
    G(glVertex2f);
    G(glDepthMask);
    G(glGetIntegerv);
    G(glColorMask);
};
#undef F
#undef G
Gl *gl;
GLuint fbo, tex;
int mode = -1; // 0 off, 'A', 'B', 'F' (whole frame turned)
bool flip;
int abPeriod;   // TH06_TATE_AB=N: the compose on only in odd stretches of N frames (an A/B cost test)
unsigned frameNo;
bool on;

// a rectangle of the game's 640x480 picture (game pixels, y down) drawn at a rectangle of the 480x640 portrait
// (portrait pixels, y down)
void Piece(float sx, float sy, float sw, float sh, float dx, float dy, float dw, float dh)
{
    // texture: the FBO's row 0 is the picture's bottom line
    float u0 = sx / 640.0f, u1 = (sx + sw) / 640.0f;
    float v0 = 1.0f - sy / 480.0f, v1 = 1.0f - (sy + sh) / 480.0f;
    // portrait (px, py) -> window (x, y up): monitor turned clockwise: portrait top = window left,
    // portrait left = window bottom... window x = py, window y (up) = px
    auto vert = [&](float u, float v, float px, float py) {
        gl->glTexCoord2f(u, v);
        if (!flip)
            gl->glVertex2f(py, px);
        else
            gl->glVertex2f(640.0f - py, 480.0f - px);
    };
    vert(u0, v0, dx, dy);
    vert(u1, v0, dx + dw, dy);
    vert(u1, v1, dx + dw, dy + dh);
    vert(u0, v1, dx, dy + dh);
}
} // namespace

void Tate::BeginFrame()
{
    if (mode < 0)
    {
        const char *m = std::getenv("TH06_TATE");
        mode = m == NULL ? 0 : (m[0] == 'A' ? 'A' : m[0] == 'F' ? 'F' : m[0] == 'N' ? 'N' : m[0] == 'D' ? 0 : 'B');
        flip = std::getenv("TH06_TATE_FLIP") != NULL;
        abPeriod = std::getenv("TH06_TATE_AB") ? std::atoi(std::getenv("TH06_TATE_AB")) : 0;
        if (mode == 0)
            return;
        gl = new Gl();
        if (gl->glGenFramebuffersEXT == NULL)
        {
            SDL_Log("TH06_TATE: no GL_EXT_framebuffer_object");
            mode = 0;
            return;
        }
        GLint oldTex = 0;
        gl->glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTex);
        gl->glGenTextures(1, &tex);
        gl->glBindTexture(GL_TEXTURE_2D, tex);
        gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 640, 480, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        gl->glBindTexture(GL_TEXTURE_2D, oldTex);
        GLuint rb;
        gl->glGenFramebuffersEXT(1, &fbo);
        gl->glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, fbo);
        gl->glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_2D, tex, 0);
        gl->glGenRenderbuffersEXT(1, &rb);
        gl->glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, rb);
        gl->glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH_COMPONENT16, 640, 480);
        gl->glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, rb);
        GLenum st = gl->glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
        SDL_Log("TH06_TATE %c: framebuffer object %s (0x%x)", mode, st == GL_FRAMEBUFFER_COMPLETE_EXT ? "complete" : "INCOMPLETE", st);
    }
    if (mode == 0)
        return;
    frameNo++;
    on = mode > 0 && (abPeriod == 0 || (frameNo / abPeriod) % 2 == 1);
    gl->glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, on ? fbo : 0);
}

void Tate::Compose()
{
    if (!on)
        return;
    gl->glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    gl->glPushAttrib(GL_ALL_ATTRIB_BITS);
    gl->glMatrixMode(GL_TEXTURE);
    gl->glPushMatrix();
    gl->glLoadIdentity();
    gl->glMatrixMode(GL_PROJECTION);
    gl->glPushMatrix();
    gl->glLoadIdentity();
    gl->glOrtho(0, 640, 0, 480, -1, 1);
    gl->glMatrixMode(GL_MODELVIEW);
    gl->glPushMatrix();
    gl->glLoadIdentity();
    gl->glViewport(0, 0, 640, 480);
    gl->glDisable(GL_DEPTH_TEST);
    gl->glDepthMask(GL_FALSE);
    gl->glDisable(GL_BLEND);
    gl->glDisable(GL_ALPHA_TEST);
    gl->glDisable(GL_FOG);
    gl->glDisable(GL_SCISSOR_TEST);
    gl->glDisable(GL_CULL_FACE);
    gl->glEnable(GL_TEXTURE_2D);
    gl->glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    gl->glColor4f(1, 1, 1, 1);
    gl->glBindTexture(GL_TEXTURE_2D, tex);
    static const bool clearFirst = std::getenv("TH06_TATE_CLEAR") != NULL; // cost test: the window cleared first
    if (clearFirst)
    {
        gl->glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        gl->glClearColor(0, 0, 0, 1);
        gl->glClear(GL_COLOR_BUFFER_BIT);
    }
    gl->glBegin(GL_QUADS);
    if (mode == 'N')
    {
        // cost test: the picture copied to the window 1:1, not turned (the price of the extra pass alone)
        gl->glTexCoord2f(0, 0); gl->glVertex2f(0, 0);
        gl->glTexCoord2f(1, 0); gl->glVertex2f(640, 0);
        gl->glTexCoord2f(1, 1); gl->glVertex2f(640, 480);
        gl->glTexCoord2f(0, 1); gl->glVertex2f(0, 480);
    }
    bool playing = g_Supervisor.curState == SUPERVISOR_STATE_GAMEMANAGER;
    if (mode == 'N')
        ;
    else if (mode == 'F' || !playing)
    {
        // menus, title, results: the whole frame turned, 480x360 in the portrait's middle
        gl->glEnd();
        gl->glDisable(GL_TEXTURE_2D);
        gl->glColor4f(0, 0, 0, 1);
        gl->glBegin(GL_QUADS);
        Piece(0, 0, 1, 1, 0, 0, 480, 140);
        Piece(0, 0, 1, 1, 0, 500, 480, 140);
        gl->glEnd();
        gl->glEnable(GL_TEXTURE_2D);
        gl->glColor4f(1, 1, 1, 1);
        gl->glBegin(GL_QUADS);
        Piece(0, 0, 640, 480, 0, 140, 480, 360);
    }
    else
    {
        // background: the sidebar tile area stretched behind the HUD (tiles are a texture of the frame)
        for (float y = 0; y < 640; y += 32)
            for (float x = 0; x < 480; x += 32)
                Piece(0, 32, 32, 32, x, y, 32, 32);
        if (mode == 'B')
        {
            Piece(32, 16, 384, 448, 0, 24, 480, 560);
            Piece(432, 58, 192, 16, 40, 4, 192, 16);    // hiscore
            Piece(432, 82, 192, 16, 256, 4, 192, 16);   // score
            Piece(432, 122, 192, 16, 24, 592, 192, 16); // player
            Piece(432, 146, 192, 16, 264, 592, 192, 16); // bomb
            Piece(432, 186, 192, 16, 24, 614, 192, 16); // power
            Piece(432, 206, 128, 16, 264, 614, 128, 16); // graze
            Piece(432, 226, 96, 16, 392, 614, 96, 16);  // point
        }
        else
        {
            Piece(32, 16, 384, 448, 48, 16, 384, 448);
            static const float rows[7][2] = {{58, 474}, {82, 494}, {122, 522}, {146, 542}, {186, 570}, {206, 590}, {226, 610}};
            for (auto &r : rows)
                Piece(432, r[0], 192, 16, 64, r[1], 192, 16);
            Piece(440, 288, 176, 176, 288, 464, 176, 176); // logo
        }
    }
    gl->glEnd();
    gl->glMatrixMode(GL_MODELVIEW);
    gl->glPopMatrix();
    gl->glMatrixMode(GL_PROJECTION);
    gl->glPopMatrix();
    gl->glMatrixMode(GL_TEXTURE);
    gl->glPopMatrix();
    gl->glPopAttrib();
}

void Tate::AfterSwap()
{
}
