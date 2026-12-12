#pragma once
#include <string>

// Rendering (adapted from Sly1-Release render.cpp's pass structure): draw records from the scene's globs, sorted by
// the Sly 2 RPL kind (DrawRpl 0x157FA0: counting sort by the 26 kinds, far-to-near for 1, 2, 5, 6, 10, 25), each
// shader drawn pass by pass with the GS state its register lists ask for (shd.cpp SHDPASS -> GL state).

#include "fastpaths.h"
#include "scene.h"

#include <glm/glm.hpp>

struct CAMERA
{
    glm::vec3 pos{0.0f};
    float yaw = 0.0f;       // degrees, around +Z (0: looking along +X)
    float pitch = 0.0f;     // degrees, up positive
    float fovY = 50.0f;     // degrees
    float sNear = 10.0f;
    float sFar = 1e6f;
    float rMRDAdjust = 1.0f;  // CM +0x1C, before the PC draw-distance multiplier
    uint32_t grfChannels = 0xFF;  // CM +0x14: the camera volume's channels (the volume tree's record masks, 0x1D5808)
    // The game's camera (cm.h): its rows (x view, y left, z up; roll included) instead of yaw / pitch.
    bool fMat = false;
    glm::mat3 mat{1.0f};

    glm::vec3 Dir() const;
    glm::mat4 MatWorldToClip(float aspect) const;
};

struct RENDEROPTS
{
    bool fCelBorders = true;
    bool fMeshes = true;
    bool fEffects = false;          // mesh type 2 (extruded shadows?): not drawn yet
    bool fShadows = true;           // mesh type 3 shadow hulls (rp 7 / 8)
    bool fCull = false;
    bool fFog = false;
    uint32_t rgbaCel = 0x80101010;  // 0x2DEB50 (GS units; its only value, the static initializer 0x16EFE0)
    uint32_t rgbaFog = 0;           // 0x2DE18C FOGCOL
    uint32_t rgbaClear = 0;
    float sFogNear = 3000, sFogFar = 30000, uFogMax = 0.3f;   // CM +0x240 / +0x244 / +0x248
};

void BuildSceneGpu(SCENE& scene);
// (PC, props.h) a model of the PC's own (not in the scene) made for the GPU (its groups' triangles; the GL bindings kept)
void BuildGlobsetGpu(GLOBSET& gs);
// (PC, props.h) the 3D point under the centre of the picture and the surface's normal there, from the last frame's depth
// (false: the sky, or not measured); measured while g_fCrosshairHit
extern bool g_fCrosshairHit;
bool FCrosshairHit(glm::vec3* ppos, glm::vec3* pnrm);
// A glob's vertex colours changed (run-time lighting): its colours again into its arena (the colour buffer only).
void UpdateGlobColorsGpu(const GLOB& glob);
// A glob's vertices moved (trails, ropes): its whole vertices (and colours) again into its arena.
void UpdateGlobVerticesGpu(const GLOB& glob);
// The same into an entry's own copy of the glob's vertices (an instance of a shared GLOBSET lit at its own place).
void UpdateGlobColorsGpu(const GLOB& glob, const struct GLGLOB* pgl);
#if SLY2_FASTPATHS
// (the Switch) UpdateGlobColorsGpu in two halves: the colours packed on any thread (the pass helpers, right after they
// light the glob), then uploaded on the game thread
struct GLOBCOLORS
{
    std::vector<uint8_t> ab;   // per vertex its colours A and B, as the colour buffer holds them
    uint8_t aMin = 255;        // the lowest colour-A alpha (GLGLOB::aMinA)
};
void PackGlobColors(const GLOB& glob, GLOBCOLORS& cols);
void UploadGlobColorsGpu(const GLOB& glob, const struct GLGLOB* pgl, const GLOBCOLORS& cols);
#endif
// A copy of a strip glob's vertices and indices for one instance (its own lit colours); not drawable until
// FlushInstanceGlobsGpu.
struct GLGLOB* PglInstanceCopyGpu(const GLOB& glob);
// A glob whose vertices move at run time (the rope meshes): its uploaded bounds set to this sphere.
void SetGlobBoundsGpu(const GLOB& glob, const glm::vec3& posCenter, float sRadius);
void FlushInstanceGlobsGpu();
// The GL texture of a shader's state frame (texture pass 0), for the 2D (kind-7 quads).
unsigned GlTextureOfShd(const SHD* pshd, int iframe);
// World start (shd.cpp ResetShaders): forgets the texture cache, keyed by the old world's records; the GL textures are
// deleted at the next lookup.
void ResetTextureCache();
void RenderScene(const SCENE& scene, const CAMERA& cam, const RENDEROPTS& opts);
// The foreground kinds 22..25 (SCENEGLOBSET::fForeground) after the HUD, over a cleared depth.
void RenderSceneForeground(const SCENE& scene, const CAMERA& cam, const RENDEROPTS& opts);

// PC addition (ninjamoves.h, Silent Sprint's afterimages): saved poses of an object's globsets drawn as flat
// translucent silhouettes into the scene target, after RenderScene: depth-tested against the scene (behind what is in
// front, no depth written), each pose once per pixel (the stencil's bit 0, cleared before each and after all), the
// destination alpha kept. A pose holds, per globset, what the scene had for it when it was taken (the group
// matrices, visibility, bone matrices); a globset no longer in the scene is drawn from its glob set's own geometry.
// Its strip groups only (no cel borders, volumes or hulls); a textured pass's cut-out texels left out.
// OpenGL on Windows and Linux only (the Switch, macOS: nothing drawn).
struct GHOSTPART
{
    const SCENEGLOBSET* psgs = nullptr;
    std::shared_ptr<GLOBSET> pglobset;
    std::vector<glm::mat4> amatGlob;
    std::vector<uint8_t> afVisible;
    std::vector<std::vector<glm::mat4>> aamatBone;
};
// (PC) The characters' own pixels this frame (an R8 mask, the frame pass's size), when the ambient occlusion or the
// level's shadows are on; 0 when not built (render.cpp FBuildCharacterMask).
unsigned TexCharacterMaskFrame();
// (PC) How opaque the see-through surfaces (glass, water, clouds: alpha-blended, drawn without the depth) in front
// of the frame's depth are, per pixel (R8, the frame pass's size), when the outlines are on; 0 when not built
// (render.cpp FBuildTranslucentMask). The depth-based outlines fade under it.
unsigned TexTranslucentMaskFrame();

// (PC debug: the debug menu's Display > Graphics > "Shadow casters") The level's shadows' casters coloured over the
// picture, each group as DrawWorldShadows sorts it (green: casts; red: left out; blue: a character, its own shadows;
// orange: a part left out, a glow or a light's volume), and the group under the centre of the picture picked
// (g_display.shadowOverlay; OpenGL on Windows and Linux only).
enum WSWHY : int
{
    WSWHY_Casts, WSWHY_Character, WSWHY_Faded, WSWHY_Sky, WSWHY_Out, WSWHY_NotMesh,
    WSWHY_Empty, WSWHY_LightVolume, WSWHY_Ps2Shadow, WSWHY_Glow,
};
const char* PchzWsWhy(int why);
struct WSPICK
{
    bool fValid = false;      // a group under the crosshair
    int oid = -1;             // its object (SCENEGLOBSET oid: -1 unknown)
    size_t ib = 0;            // its glob set's place in the stream (told apart when the oid is not known)
    int iglob = 0, cglob = 0; // the group, of the set's
    int why = WSWHY_Casts;    // the object's or the group's reason (WSWHY_Casts: the group casts)
    int csubCast = 0, csubLeft = 0, whySub = WSWHY_Casts;   // its parts: casting, left out (and the first one's reason)
    int kind = 0;             // its render kind (rp & 0x1F)
    float sRadius = 0.0f;     // the object's bounding radius (0: none known)
    bool fSkinned = false;
};
const WSPICK& WspickCur();

// (PC debug: the debug menu's Display > Graphics > "Texture picker", display.h texturePicker) The part of a group under
// the centre of the picture, drawn brighter, and its texture: its name in the mods folder (texmod.h), its size, where
// its replacement comes from. OpenGL on Windows and Linux only.
struct TEXPICK
{
    bool fValid = false;
    int oid = -1, iglob = 0, cglob = 0, isub = 0, csub = 0;
    bool fTextured = false;   // (an untextured part: no name)
    std::string name;         // "<W>x<H>_<hash>.png"
    int dx = 0, dy = 0;
    int nSource = 0;          // 0 the original, 1 the mods folder's, 2 the texture pack's
};
const TEXPICK& TexpickCur();
// The picked texture written into Mods/Textures for editing (an existing file left alone); a line for the debug menu
bool FCopyPickedTextureToMods(std::string* pstr);
// The picked object's model (its shown groups, as posed this frame) written for Blender as Mods/Models/Export/
// <name>_oid<oid>[_g<group>[_r<metres>]].glb (modelexport.h); a line for the debug menu. sRadius: 0 the whole object;
// < 0 the picked group alone; > 0 the groups whose middles are within sRadius (game units) of the picked group's
// (a level built as one object). A part of an object is placed with the picked group's middle at the origin.
// others: 0 this object alone; 1 its parts too (the objects under it, game.cpp's g_papaloScene: their whole models);
// 2 every object's groups within sRadius too (not the characters)
bool FExportPickedModel(const std::string& name, float sRadius, std::string* pstr, int others = 0);
// game.cpp: the ALO of each scene entry (scene.aglobset's order), for the export's parts
struct ALO;
extern const std::vector<ALO*>* g_papaloScene;
// The mods folder's textures read again and every texture made again from them (the edits shown at once)
void ReloadTextureMods();

// (PC) The GPU time of the passes the PC added (the level's shadow map and its look-up, the lamps' maps and theirs, the
// characters' and the see-through masks), measured while g_fAddedGpuTimes (the debug menu's Perf Display sets it):
// one line, "" when off or nothing ran.
enum AGT : int { AGT_WsMap, AGT_WsApply, AGT_LampMaps, AGT_LampApply, AGT_Masks, AGT_CharMask, AGT_Max };
extern bool g_fAddedGpuTimes;
std::string StrAddedGpuTimes();

struct GHOSTDRAW
{
    const std::vector<GHOSTPART>* papart = nullptr;
    glm::vec4 rgba{0.0f};   // 0..1, straight alpha
    int mode = 0;           // 0 a silhouette (once per pixel, blended); 1 a glow recoloured, added (ghost.frag)
    bool fAdditiveOnly = false;   // only the parts the game draws added (GS ALPHA (Cs - 0) As + Cd): a glow without its
                                  // emblem (Leaping Dragon's aura)
    bool fOver = false;           // a silhouette over the actor's own surfaces too (its current pose: Shadow Cloak), not
                                  // only where it is in front of the scene
};
void RenderGhostPoses(const SCENE& scene, const CAMERA& cam, const std::vector<GHOSTDRAW>& adraw);
// (PC) A glowing outer edge round objects, seen through walls (ancestors.cpp Treasure Sense: the clue bottles): each
// part (a rigid group at its matrix, as the extra draws) drawn into a mask with no depth test, at its brightness g
// (0..1), then a glow of rgb round the mask's shapes, radius about 7 pixels at 1080 lines, added over the 3D picture
// (xrayglow.frag). OpenGL on Windows and Linux only.
struct XRAYPART { const SCENEGLOBSET* psgs = nullptr; size_t iglob = 0; glm::mat4 mat{1.0f}; float g = 1.0f; };   // (a rigid group at mat)
void RenderXrayOutlines(const SCENE& scene, const CAMERA& cam, const std::vector<XRAYPART>& apart, const glm::vec3& rgb);
// (VR, vr.h) Both eyes of a stereo frame: the scene's records are chosen once (culled with matCull from posCenter,
// sorted, uploaded), then drawn into each eye's target with its own matrix.
struct STEREOVIEW
{
    glm::mat4 amatWorldToClip[2]{glm::mat4(1.0f), glm::mat4(1.0f)};
    glm::vec3 apos[2]{glm::vec3(0.0f), glm::vec3(0.0f)};
    glm::mat4 matCull{1.0f};        // a frustum holding both eyes' (the records' culling, billboards' up)
    glm::vec3 posCenter{0.0f}, dirCenter{1, 0, 0};
    unsigned afbo[2]{0, 0};
    int dx = 1, dy = 1;
    bool fMultiview = false;           // (OpenGL ES, GL_OVR_multiview2) afbo[0] holds both eyes as two views
    unsigned texMultiviewColor = 0;    // its colour (a two-layer array): the shadow phases' frame copies
};
// The render targets, then the frame's pass and the foreground kinds, into both eyes.
void RenderSceneStereo(const SCENE& scene, const CAMERA& cam, const RENDEROPTS& opts, const STEREOVIEW& sv);

// More instances of loaded globs to draw this frame (RIPs' models: the glob iglob of an entry at mat, faded by
// alpha); the particles fill them through the hook.
struct EXTRADRAW
{
    const SCENEGLOBSET* psgs = nullptr;
    size_t iglob = 0;
    glm::mat4 mat{1.0f};
    float alpha = 1.0f;
    bool fBounds = false;
    glm::vec3 posBounds{0.0f};
    float sBoundsRadius = 0.0f, sMRD = 1e10f;
    bool fNoOutline = false;   // (PC) kept out of the depth outlines (the job markers, marker.cpp: post.cpp outline.frag)
};
using PFNEXTRADRAWS = void (*)(const SCENE& scene, std::vector<EXTRADRAW>& aextra);
extern PFNEXTRADRAWS g_pfnExtraDraws;

struct RENDERSTATS
{
    int cdraw = 0, cpass = 0, ccel = 0, ctexture = 0, cfailTexture = 0;
    int cbatch = 0;     // GL draw calls for the passes (glMultiDrawElementsIndirect runs and special draws)
    int cculled = 0;    // records outside the view frustum
    int cmrd = 0;       // records beyond their MRD
};
extern RENDERSTATS g_renderstats;
