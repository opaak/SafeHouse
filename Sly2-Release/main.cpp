// Sly2-Release: Sly 2: Band of Thieves as a native PC port (see PLAN.md).
// Development commands for now; the game loop comes with milestone M2/M3.

#include "renderer.h"
#include "renderer_choice_test.h"
#include "audio.h"
#include "../platform/audio_devices.h"
#include "rumble.h"
#include "actioninput.h"
#include "bis.h"
#include "display.h"
#include "brx.h"
#include "cls.h"
#include "disc.h"
#include "convert.h"
#include "langstore.h"
#include "worldparts.h"
#include "texmod.h"
#include "region.h"
#include "readtrace.h"
#include "sw.h"
#include "game.h"
#include "scene.h"
#include "view.h"
#include "moviegl.h"
#include "fmv.h"
#include "sound.h"
#include "splicecheck.h"
#include "animtest.h"
#include "../platform/platform.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <functional>
#include <memory>
#include <map>
#include <string>

int CrvCheck(const std::string& pathTrace, const std::string& pathRam, const std::string& world);  // cmcheck.cpp
int ActorCheck(const std::string& pathTrace, const std::string& ranges, const std::string& pathRam);  // cmcheck.cpp
int CmCheck(const std::string& pathTrace, const std::string& pathRam, const std::string& ranges, bool fFree, bool fVerbose);  // cmcheck.cpp

namespace
{
// The game's data (disc.h): --disc PATH (a converted installation folder or, the developer option, a disc image),
// else the data directory (the launcher's --data-dir: the converted installation; an old disc-image install's
// disc.iso is still opened when it has no manifest, and the game says to re-install).
std::string DiscPath(const std::string& explicitDisc)
{
    if (!explicitDisc.empty()) return explicitDisc;
    const std::filesystem::path dir = cane::dataDirectory();
    if (!std::filesystem::is_regular_file(dir / "extraction_manifest.json") && std::filesystem::is_regular_file(dir / "disc.iso"))
    {
        std::fprintf(stderr, "Sly 2 is installed as a disc image (an older SafeHouse): install it again from the launcher "
                             "to convert it. Playing from the image for now.\n");
        return cane::utf8(dir / "disc.iso");
    }
    return cane::utf8(dir);
}

int ListKeys()
{
    for (const auto& [va, fk] : g_disc.ElfKeys())
        std::printf("0x%06X id %5u sector 0x%06X cb 0x%08X\n", va, fk.id, fk.isector, fk.cb);
    return 0;
}

std::string g_ramPath;

int TestLoad(const std::string& worldPath, const std::string& mapPath, bool fVerbose)
{
    std::ifstream in(cane::path(worldPath), std::ios::binary);
    std::vector<uint8_t> ab((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    SCENE scene;
    std::string error;
    const bool fOk = FLoadSceneFromMap(ab, mapPath, scene, fVerbose, error);
    std::printf("texture blocks %d, bulk blocks %d: CLUTs %d BMPs %d SAAs %d shaders %d (filtered %d, shared %d)\n",
                scene.cblockShd, g_shdstats.cbulk, g_shdstats.cclut, g_shdstats.cbmp, g_shdstats.csaa, g_shdstats.cshd,
                g_shdstats.cfiltered, g_shdstats.cshared);
    std::printf("globsets %d: globs %d (types %d/%d/%d/%d, filtered %d), instances %d, skinned %d, vertices %d, "
                "triangles %d, cel edges %d, effect strips %d, entries without shader %d\n",
                g_globstats.cglobset, g_globstats.cglob, g_globstats.cmeshk[0], g_globstats.cmeshk[1], g_globstats.cmeshk[2],
                g_globstats.cmeshk[3], g_globstats.cfiltered, g_globstats.cinstance, g_globstats.cskinned, g_globstats.cvtx,
                g_globstats.ctri, g_globstats.cedge, g_globstats.cfx, g_globstats.cnoshd);
    {
        int csub = 0, csaa = 0; std::map<int, int> mpcid;
        for (const SCENEGLOBSET& sgs : scene.aglobset) for (const GLOB& g : sgs.pglobset->aglob) for (const SUBGLOB& sub : g.asubglob) { ++csub; if (sub.psaa) { ++csaa; ++mpcid[sub.psaa->cid]; } }
        std::printf("entries %d, animated %d:", csub, csaa);
        for (auto [cid, c] : mpcid) std::printf(" cid %d x%d", cid, c);
        std::printf("\n");
        std::map<int, int> mpall; for (const auto& psaa : g_shds.asaa) ++mpall[psaa->cid];
        std::map<std::string, int> mpk;
        for (const SCENEGLOBSET& sgs : scene.aglobset) for (const GLOB& g : sgs.pglobset->aglob)
        {
            char sz[96];
            if (g.meshk >= 2) for (const SUBFX& fx : g.asubfx) { std::snprintf(sz, sizeof(sz), "meshk %d rp %d shdk %d grfshd 0x%X rgba %08X %08X", g.meshk, g.rp, fx.pshd ? fx.pshd->shdk : -1, fx.pshd ? fx.pshd->grfshd : 0, fx.pshd ? fx.pshd->argba[0] : 0, fx.pshd ? fx.pshd->argba[1] : 0); ++mpk[sz]; }
            else for (const SUBGLOB& sub : g.asubglob) if (sub.pshd && (sub.pshd->shdk == 2 || sub.pshd->shdk == 3 || g.rp == 11 || g.rp == 13 || g.rp == 15 || g.rp == 18 || g.rp == 7 || g.rp == 8)) { std::snprintf(sz, sizeof(sz), "meshk %d rp %d shdk %d grfshd 0x%X rgba %08X %08X %08X tex %zu", g.meshk, g.rp, sub.pshd->shdk, sub.pshd->grfshd, sub.pshd->argba[0], sub.pshd->argba[1], sub.pshd->argba[2], sub.pshd->atex.size()); ++mpk[sz]; }
        }
        for (auto& [k, c] : mpk) std::printf("  %s x%d\n", k.c_str(), c);
        int crp[32] = {};
        for (const SCENEGLOBSET& sgs : scene.aglobset) for (const GLOB& g : sgs.pglobset->aglob) ++crp[g.rp & 31];
        std::printf("rp histogram:"); for (int i = 0; i < 32; ++i) if (crp[i]) std::printf(" %d:%d", i, crp[i]); std::printf("\n");
        std::printf("SAA classes:"); for (auto [cid, c] : mpall) std::printf(" %d x%d", cid, c); std::printf("\n");
    }
    {
        int celem = 0, cext = 0;
        for (const auto& pso : scene.aso) { celem += int(pso->aelem.size()); cext += pso->fExternal; }
        std::printf("screen objects %zu (external %d), elements %d\n", scene.aso.size(), cext, celem);
        int cq = 0, cqShd = 0, cqBmp = 0;
        std::function<void(const std::vector<SELEM>&)> walk = [&](const std::vector<SELEM>& ae) {
            for (const SELEM& e : ae)
            {
                if (e.kind == SELEMK_Image || e.kind == SELEMK_Quad)
                {
                    ++cq;
                    bool fShd = false;
                    for (const auto& pshd : g_shds.ashd) if (pshd->id == e.idTexture) fShd = true;
                    cqShd += fShd;
                    cqBmp += g_shds.mpidbmp.count(e.idTexture) ? 1 : 0;
                    if (cq <= 5) std::printf("  quad kind %u id 0x%X rect %d %d %d %d shd %d\n", e.kind, e.idTexture, e.x0, e.y0, e.x1, e.y1, int(fShd));
                }
                if (e.kind == SELEMK_Set) walk(e.asub);
            }
        };
        for (const auto& pso : scene.aso) walk(pso->aelem);
        std::printf("  quads %d: with a shader of that id %d, a bitmap %d\n", cq, cqShd, cqBmp);
        for (const FONTBRX& f : FindFonts(scene.aso))
        {
            std::printf("  font: object 0x%X element %d, %zu glyphs:", f.pso->oid, f.ifont, f.pset->aul.size());
            if (f.pset->aul.size() < 40) for (uint32_t c : f.pset->aul) std::printf(" %c", char(c));
            std::printf("\n");
            std::map<uint32_t, int> mprgba; std::map<int, int> mpprim;
            for (const SELEM& g : f.pset->asub) for (const SPOLY& p : g.apoly) { ++mprgba[p.rgba]; ++mpprim[p.primitive * 1000 + p.control]; }
            for (auto [k, c] : mprgba) std::printf("    rgba %08X x%d\n", k, c);
            for (auto [k, c] : mpprim) std::printf("    prim %d control %d x%d\n", k / 1000, k % 1000, c);
            const SELEM* pa = f.PglyphFromCh('A');
            if (pa) for (const SPOLY& p : pa->apoly) { std::printf("    A poly prim %d cv %zu:", p.primitive, p.axy.size()); for (auto& v : p.axy) std::printf(" %d,%d", v[0], v[1]); std::printf("\n"); }
            std::printf("    width A %.1f\n", f.DxFromCh('A'));
        }
    }
    std::printf("strips %d (starting at an odd vertex: %d)\n", g_globstats.cstrip, g_globstats.cstripOdd);
    if (!fOk) { std::printf("FAILED: %s\n", error.c_str()); return 1; }
    std::printf("all blocks end where the map says\n");
    if (!g_ramPath.empty())
    {
        const int c = CApplyRamTransforms(scene, g_ramPath);
        std::printf("reference RAM: %d of %zu globsets located\n", c, scene.aglobset.size());
        if (fVerbose)
            for (const SCENEGLOBSET& sgs : scene.aglobset)
                if (sgs.fTransform)
                    std::printf("  glob at %9zu -> 0x%06X pos %.1f %.1f %.1f\n", sgs.ib, sgs.vaGlob, sgs.amatGlob[0][3][0],
                                sgs.amatGlob[0][3][1], sgs.amatGlob[0][3][2]);
    }
    return 0;
}

int DumpWorld(const FK& fk, const std::string& out)
{
    std::vector<uint8_t> ab = g_disc.ReadWorld(fk);
    std::printf("world id %u: %zu bytes decompressed\n", fk.id, ab.size());
    if (!out.empty())
    {
        std::ofstream(cane::path(out), std::ios::binary).write(reinterpret_cast<const char*>(ab.data()), std::streamsize(ab.size()));
        std::printf("written to %s\n", out.c_str());
    }
    CBinaryInputStream bis;
    bis.OpenBuffer(std::move(ab));
    const int cgroup = bis.S16Read();
    for (int i = 0; i < cgroup; ++i)
    {
        char name[64];
        bis.ReadBytes(name, sizeof(name));
        const int32_t a = bis.S32Read(), b = bis.S32Read(), c = bis.S32Read(), d = bis.S32Read(), cinst = bis.S32Read();
        std::printf("group %3d %-40.64s %d %d %d %d instances %d\n", i, name, a, b, c, d, cinst);
    }
    return 0;
}

// Per ALO: oid and each transform record's world translation (to compare with the reference's records +0x70)
void DumpXfs(const SW* psw, FILE* pf)
{
    for (int cid = 0x30; cid < 0x6D; ++cid)
        for (const LO* plo : psw->mpcidaplo[cid])
        {
            const ALO* palo = static_cast<const ALO*>(plo);
            std::fprintf(pf, "%d %zu", plo->oid, palo->axf.size());
            if (std::getenv("DUMPXF_OPTS"))
            {
                std::fprintf(pf, " opts");
                for (const OPT& o : plo->aopt)
                {
                    std::fprintf(pf, " %d:%d", o.eopid, o.aval.empty() ? 0 : o.aval[0].n);
                    if (!o.aval.empty() && !o.aval[0].an.empty())
                    {
                        std::fprintf(pf, "[");
                        for (int16_t k : o.aval[0].an) std::fprintf(pf, "%d,", k);
                        std::fprintf(pf, "]");
                    }
                }
                std::fprintf(pf, " parent %d", plo->paloParent ? plo->paloParent->oid : -1);
            }
            for (const auto& pxf : palo->axf)
                std::fprintf(pf, " %.1f,%.1f,%.1f", pxf->matWorld[3].x, pxf->matWorld[3].y, pxf->matWorld[3].z);
            std::fputc('\n', pf);
        }
}

void DumpObjects(const SW* psw, FILE* pf)
{
    std::fprintf(pf, "# cid class oid parent-oid group name\n");
    for (int cid = 0; cid < CID_Max; ++cid)
        for (const LO* plo : psw->mpcidaplo[cid])
        {
            // (world files carry no object names: objects are known by oid; the class name is printed)
            const std::string name = "-";
            std::fprintf(pf, "0x%02X %s %d %d %d %s", cid, g_acls[cid].name, plo->oid,
                         plo->paloParent ? plo->paloParent->oid : -1, plo->igrp, name.c_str());
            if (std::getenv("SLY2_DUMP_EXTRA"))
            {
                const LO* proot = plo;
                while (proot->paloParent) proot = proot->paloParent;
                const WE* pwe = proot->igrp >= 0 && proot->igrp < int(psw->awe.size()) ? &psw->awe[proot->igrp] : nullptr;
                std::fprintf(pf, " root %d clone %d x5c %d used %d cinst %d frame %d", proot->oid, proot->iclone,
                             pwe ? pwe->x5C : -9, pwe ? pwe->cUsed : -9, pwe ? pwe->cinst : -9, plo->pframe ? 1 : 0);
                std::fprintf(pf, " grfLoad 0x%x st %d removed %d inworld %d mask 0x%x radius %g opts", plo->grfLoad, plo->st, plo->fRemoved,
                             plo->fInWorld, plo->bMask, plo->sRadius);
                for (const OPT& o : plo->aopt)
                {
                    std::fprintf(pf, " %d:%d", o.eopid, o.aval.empty() ? 0 : o.aval[0].n);
                    if (!o.aval.empty() && !o.aval[0].an.empty())
                    {
                        std::fprintf(pf, "[");
                        for (int16_t k : o.aval[0].an) std::fprintf(pf, "%d,", k);
                        std::fprintf(pf, "]");
                    }
                }
            }
            std::fputc('\n', pf);
        }
}
}

int PhysCheckMain(const std::vector<std::string>& args);  // physcheck.cpp

#include "pcguard.h"
#include "vr.h"

#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__)
#include <csignal>
#include <execinfo.h>
#include <unistd.h>
namespace
{
// a crash's stack on stderr (the release has no debugger): the addresses for addr2line
void OnCrashSignal(int sig)
{
    void* apv[64];
    const int c = backtrace(apv, 64);
    const char sz[] = "Sly2-Release: crashed, stack:\n";
    (void)!write(2, sz, sizeof(sz) - 1);
    backtrace_symbols_fd(apv, c, 2);
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
}
#endif

#ifdef __SWITCH__
// (the Switch: SafeHouse.nro runs this one as the PC launcher would, cane_game_sly2 at the end of this file)
#include "../platform/switch/runtime.h"
#define main Sly2Main
#endif

int main(int argc, char** argv)
{
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__)
    std::signal(SIGSEGV, OnCrashSignal);
    std::signal(SIGABRT, OnCrashSignal);
#endif
    SetRendererRelaunch(argc, argv);   // (renderer.h: a Vulkan error in the first seconds restarts on OpenGL)
    // the mods' audio tools (audiomod.cpp: --make-music, --make-vpk, --make-vag, --export-wav): no game data needed
    {
        int AudioToolMain(int, char**);
        if (const int rc = AudioToolMain(argc, argv); rc >= 0) return rc;
    }
    std::string dumpXf;
    GAMEOPTS go;
    bool fGame = false;
    bool fExportTextures = false;   // (--export-textures: without --convert, the export command)
    bool fWorldGiven = false;   // (no --world with the launcher's --data-dir: the game as released, from the boot)
    std::string disc, out, trace, dumpObjects, dirMaps = "build/loadmaps";
    bool fVerbose = false;
    int idSong = -1, istem = 1;
    double tSeconds = -1.0;  // (unset: 30 s for the sound commands, the whole movie)
    std::string modsDir, texturePack, languagesDir;
    bool fModsGiven = false, fLanguagesGiven = false;
    LANGIMPORT limport;
    const char* command = nullptr;
    const char* arg = nullptr;
    int filter = -2;
    bool fDumpObjects = false;
    bool fPs3HdPng = false;
    const char* arg2 = nullptr;
    int animRefB = 0;
    VIEWOPTS vo;
    std::string cmRanges = "2DDED0+6A0,2DFBC0+2240,FB1580+1100,FB37E0+80,140C9F0+600,1486000+3400";
    bool fCmFree = false;
    struct { bool fAspect = false; DISPASPECT aspect = DISPASPECT_Fit; int internalHeight = -1, frameRate = -1, vsync = -1, window = -1, wideBackgrounds = -1, hqLogo = -1, longShadows = -1, fastShadows = -1, msaa = -1, alphaCoverage = -1, postAa = -1, upscaler = -1, sharpness = -1, aniso = -1, bloom = -1, grade = -1, vignette = -1, outlines = -1, ao = -1, softShadows = -1, shadowMaps = -1, worldShadows = -1, smoothChars = -1, smoothStrength = -1; float drawDistance = -1; } dispo;
    std::vector<std::string> rest, physArgs;
    RENDERER rendererArg = RENDERER::Auto;
    bool fRendererArg = false;
    // (vr.h) SLY2N_VR=1 as --vr; Android: a headset's runtime is tried always (none: the game as on a phone)
#if defined(__ANDROID__)
    vr::Request(true);
#endif
    // (SLY2N_VR=0: no VR, also on Android: the flat game on a headset, device tests)
    if (const char* sz = std::getenv("SLY2N_VR"); sz) vr::Request(std::atoi(sz) != 0);
    for (int i = 1; i < argc; ++i)
    {
        if (!std::strcmp(argv[i], "--disc") && i + 1 < argc) disc = argv[++i];
        else if (!std::strcmp(argv[i], "--mods") && i + 1 < argc) { modsDir = argv[++i]; fModsGiven = true; }
        else if (!std::strcmp(argv[i], "--texture-pack") && i + 1 < argc) texturePack = argv[++i];
        // (texmod.h: the texture cache's folder, else the user's cache folder; its commands)
        else if (!std::strcmp(argv[i], "--cache-dir") && i + 1 < argc) cane::cacheOverride = cane::absolutePath(cane::path(argv[++i]));
        else if (!std::strcmp(argv[i], "--clear-texture-cache")) command = "clear-texture-cache";
        else if (!std::strcmp(argv[i], "--build-texture-cache")) command = "build-texture-cache";
        else if (!std::strcmp(argv[i], "--texcache-selftest") && i + 1 < argc) { command = "texcache-selftest"; arg = argv[++i]; }
        // the launcher's runtime contract: --data-dir <installations/sly2> --user-dir <profile>/sly2
        else if (!std::strcmp(argv[i], "--data-dir") && i + 1 < argc) cane::dataOverride = cane::absolutePath(cane::path(argv[++i]));
        else if (!std::strcmp(argv[i], "--user-dir") && i + 1 < argc) cane::userOverride = cane::absolutePath(cane::path(argv[++i]));
        // display options for this run (over Settings.ini; display.h)
        else if (!std::strcmp(argv[i], "--aspect") && i + 1 < argc)
        {
            if (!FParseAspect(argv[++i], dispo.aspect)) { std::fprintf(stderr, "bad --aspect (fit, 4:3, 16:9, 16:10, ps2-4:3, ps2-16:9)\n"); return 2; }
            dispo.fAspect = true;
        }
        else if (!std::strcmp(argv[i], "--internal-res") && i + 1 < argc) dispo.internalHeight = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--frame-rate") && i + 1 < argc) dispo.frameRate = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--draw-distance") && i + 1 < argc) dispo.drawDistance = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--vsync") && i + 1 < argc) dispo.vsync = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--wide-backgrounds") && i + 1 < argc) dispo.wideBackgrounds = std::atoi(argv[++i]);   // (the launcher's option)
        else if (!std::strcmp(argv[i], "--hq-logo") && i + 1 < argc) dispo.hqLogo = std::atoi(argv[++i]);   // (QoL: the launcher's logo in the front end)
        else if (!std::strcmp(argv[i], "--long-shadows") && i + 1 < argc) dispo.longShadows = std::atoi(argv[++i]);   // (QoL: display.h fLongShadows)
        else if (!std::strcmp(argv[i], "--fast-shadows") && i + 1 < argc) dispo.fastShadows = std::atoi(argv[++i]);   // (low-end: display.h fFastShadows)
        else if (!std::strcmp(argv[i], "--window-mode") && i + 1 < argc) dispo.window = std::atoi(argv[++i]);
        // (image quality: display.h; --msaa 0 / 2 / 4 / 8, --upscaler 0 bilinear / 1 sharp, --sharpness 0..100,
        // --aniso 1 / 2 / 4 / 8 / 16, --post-aa 0 off / 1 FXAA, --alpha-coverage 0 / 1)
        else if (!std::strcmp(argv[i], "--msaa") && i + 1 < argc) dispo.msaa = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--alpha-coverage") && i + 1 < argc) dispo.alphaCoverage = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--post-aa") && i + 1 < argc) dispo.postAa = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--upscaler") && i + 1 < argc) dispo.upscaler = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--sharpness") && i + 1 < argc) dispo.sharpness = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--aniso") && i + 1 < argc) dispo.aniso = std::atoi(argv[++i]);
        // (the picture: display.h; --bloom 0..100, --grade 0 original / 1 vivid / 2 LUT, --vignette 0..100,
        // --outlines 0 original / 1 silhouettes / 2 silhouettes and creases)
        else if (!std::strcmp(argv[i], "--bloom") && i + 1 < argc) dispo.bloom = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--grade") && i + 1 < argc) dispo.grade = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--vignette") && i + 1 < argc) dispo.vignette = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--outlines") && i + 1 < argc) dispo.outlines = std::atoi(argv[++i]);
        // (lighting: display.h; --ao 0..100, --soft-shadows 0 original / 1 soft / 2 softer)
        else if (!std::strcmp(argv[i], "--ao") && i + 1 < argc) dispo.ao = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--soft-shadows") && i + 1 < argc) dispo.softShadows = std::atoi(argv[++i]);
        // (TEST, character shadow maps: display.h; --shadow-maps 0 the volumes / 1 the maps)
        else if (!std::strcmp(argv[i], "--shadow-maps") && i + 1 < argc) dispo.shadowMaps = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--world-shadows") && i + 1 < argc) dispo.worldShadows = std::atoi(argv[++i]);   // (TEST: display.h)
        // (TEST, character smoothing: display.h; --smooth-chars 0 off / 2..4, --smooth-strength 0..100)
        else if (!std::strcmp(argv[i], "--smooth-chars") && i + 1 < argc) dispo.smoothChars = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--smooth-strength") && i + 1 < argc) dispo.smoothStrength = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--renderer") && i + 1 < argc)   // (renderer.h: auto, vulkan, opengl)
        {
            if (!FParseRenderer(argv[++i], &rendererArg)) { std::fprintf(stderr, "bad --renderer (auto, vulkan, opengl)\n"); return 2; }
            fRendererArg = true;
        }
        else if (!std::strcmp(argv[i], "--out") && i + 1 < argc) out = argv[++i];
        else if (!std::strcmp(argv[i], "--list-keys")) command = "list-keys";
        else if (!std::strcmp(argv[i], "--vt-dump") && i + 1 < argc) { command = "vt-dump"; arg = argv[++i]; }  // (vtaudit.cpp)
        else if (!std::strcmp(argv[i], "--maps") && i + 1 < argc) dirMaps = argv[++i];
        else if (!std::strcmp(argv[i], "-v")) fVerbose = true;
        else if (!std::strcmp(argv[i], "--blends") || !std::strcmp(argv[i], "--ai") || !std::strcmp(argv[i], "--ai-carry")) {}  // (anim-ref)
        else if (!std::strcmp(argv[i], "--splice-selftest")) command = "splice-selftest";
        else if (!std::strcmp(argv[i], "--action-input-selftest")) command = "action-input-selftest";
        else if (!std::strcmp(argv[i], "--settings-selftest")) command = "settings-selftest";
        else if (!std::strcmp(argv[i], "--renderer-selftest")) command = "renderer-selftest";
        else if (!std::strcmp(argv[i], "--rumble-selftest")) command = "rumble-selftest";
        else if (!std::strcmp(argv[i], "--audio-selftest")) { command = "audio-selftest"; if (i + 1 < argc && argv[i + 1][0] != '-') arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--list-audio-devices")) command = "list-audio-devices";
        else if (!std::strcmp(argv[i], "--parse-splice") && i + 1 < argc) { command = "parse-splice"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--eval-splice") && i + 1 < argc) { command = "eval-splice"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--dump-world") && i + 1 < argc) { command = "dump-world"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--load-world") && i + 1 < argc) { command = "load-world"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--load-trace") && i + 1 < argc) trace = argv[++i];
        else if (!std::strcmp(argv[i], "--dump-xf") && i + 1 < argc) dumpXf = argv[++i];
        else if (!std::strcmp(argv[i], "--world") && i + 1 < argc)
        {
            fWorldGiven = true;
            // W or W:TASK (a job start, like the reference's --warp)
            std::string w = argv[++i];
            const size_t colon = w.find(':');
            if (colon != std::string::npos) { go.task = std::atoi(w.c_str() + colon + 1); w = w.substr(0, colon); }
            go.world = w;
            fGame = true;
        }
        else if (!std::strcmp(argv[i], "--frames") && i + 1 < argc) { go.cframe = std::atoi(argv[++i]); fGame = true; }
        else if (!std::strcmp(argv[i], "--headless")) { go.fHeadless = true; fGame = true; }
        else if (!std::strcmp(argv[i], "--vr")) vr::Request(true);   // (vr.h: a headset through OpenXR, if there is one)
        else if (!std::strcmp(argv[i], "--fixed-dt")) go.fFixedDt = true;
        else if (!std::strcmp(argv[i], "--save") && i + 1 < argc) go.save = argv[++i];
        else if (!std::strcmp(argv[i], "--print-progress") && i + 1 < argc) { go.aprintProgress.push_back(argv[++i]); fGame = true; }
        else if (!std::strcmp(argv[i], "--frame-dump") && i + 1 < argc) { go.frameDump = argv[++i]; fGame = true; }
        else if (!std::strcmp(argv[i], "--sly-start") && i + 1 < argc) { go.slyStart = argv[++i]; fGame = true; }
        else if (!std::strcmp(argv[i], "--sly-ref") && i + 1 < argc) go.slyRef = argv[++i];
        else if (!std::strcmp(argv[i], "--gang-start") && i + 1 < argc) { go.gangStart = argv[++i]; fGame = true; }
        else if (!std::strcmp(argv[i], "--gang-ref") && i + 1 < argc) go.gangRef = argv[++i];
        else if (!std::strcmp(argv[i], "--press-vblank-base") && i + 1 < argc) go.vbBase = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--press") && i + 1 < argc)
        {
            if (!FParseJoyPresses(argv[++i], go.apress)) { std::fprintf(stderr, "bad --press\n"); return 2; }
        }
        else if (!std::strcmp(argv[i], "--filter") && i + 1 < argc) filter = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--dump-objects"))
        {
            fDumpObjects = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') dumpObjects = argv[++i];
        }
        else if (!std::strcmp(argv[i], "--test-load") && i + 2 < argc) { command = "test-load"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--ram") && i + 1 < argc) g_ramPath = argv[++i];
        else if (!std::strcmp(argv[i], "--anim-test") && i + 1 < argc) { command = "anim-test"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--anim-pose") && i + 2 < argc) { command = "anim-pose"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--ai-free") && i + 3 < argc) { command = "ai-free"; arg = argv[++i]; arg2 = argv[++i]; animRefB = ++i; }
        else if (!std::strcmp(argv[i], "--anim-run") && i + 3 < argc) { command = "anim-run"; arg = argv[++i]; arg2 = argv[++i]; animRefB = ++i; }
        else if (!std::strcmp(argv[i], "--anim-ref") && i + 3 < argc) { command = "anim-ref"; arg = argv[++i]; arg2 = argv[++i]; animRefB = ++i; }
        else if ((!std::strcmp(argv[i], "--frames") || !std::strcmp(argv[i], "--dump") || !std::strcmp(argv[i], "--then")) && i + 1 < argc) ++i;  // (anim-test / anim-ref)
        else if (!std::strcmp(argv[i], "--cm-check") && i + 1 < argc) { command = "cm-check"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--cm-ranges") && i + 1 < argc) cmRanges = argv[++i];
        else if (!std::strcmp(argv[i], "--cm-free")) fCmFree = true;
        else if (!std::strcmp(argv[i], "--crv-check") && i + 1 < argc) { command = "crv-check"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--actor-check") && i + 1 < argc) { command = "actor-check"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--view-world") && i + 1 < argc) { command = "view-world"; vo.iworld = std::atoi(argv[++i]); }
        else if (!std::strcmp(argv[i], "--screenshot") && i + 1 < argc) vo.screenshot = argv[++i];
        else if (!std::strcmp(argv[i], "--camera") && i + 1 < argc) vo.camera = argv[++i];
        else if (!std::strcmp(argv[i], "--camera-ram") && i + 1 < argc) vo.cameraRam = argv[++i];
        else if (!std::strcmp(argv[i], "--loadmaps") && i + 1 < argc) vo.loadmaps = argv[++i];
        else if (!std::strcmp(argv[i], "--size") && i + 1 < argc) std::sscanf(argv[++i], "%dx%d", &vo.width, &vo.height);
        else if (!std::strcmp(argv[i], "--msaa") && i + 1 < argc) dispo.msaa = vo.msaa = std::atoi(argv[++i]);   // (the game: over Settings.ini)
        else if (!std::strcmp(argv[i], "--no-cel")) vo.fNoCel = true;
        else if (!std::strcmp(argv[i], "--from-map")) vo.fFromMap = true;
        else if (!std::strcmp(argv[i], "--no-fog")) vo.fNoFog = true;
        else if (!std::strcmp(argv[i], "--no-shadow")) vo.fNoShadow = true;
        else if (!std::strcmp(argv[i], "--time") && i + 1 < argc) vo.tAnim = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--text-test") && i + 2 < argc) { command = "view-world"; vo.iworld = std::atoi(argv[++i]); vo.textTest = argv[++i]; }
        else if (!std::strcmp(argv[i], "--text-size") && i + 1 < argc) vo.textSize = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--hud-ram") && i + 1 < argc) vo.hudRam = argv[++i];
        else if (!std::strcmp(argv[i], "--screens") && i + 1 < argc) vo.screens = argv[++i];
        else if (!std::strcmp(argv[i], "--bench") && i + 1 < argc) vo.cframeBench = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--fade") && i + 1 < argc) vo.fade = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--letterbox") && i + 1 < argc) vo.letterbox = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--wipe") && i + 1 < argc) vo.wipe = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--approx-light")) vo.fApproxLight = true;
        else if (!std::strcmp(argv[i], "--ram-lights")) vo.fRamLights = true;
        else if (!std::strcmp(argv[i], "--particles") && i + 1 < argc) vo.tParticles = float(std::atof(argv[++i]));
        else if (!std::strcmp(argv[i], "--burst") && i + 1 < argc) vo.oidBurst = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--list-sounds") && i + 1 < argc) { command = "list-sounds"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--play-music") && i + 1 < argc) { command = "play-music"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--play-sfx") && i + 1 < argc) { command = "play-sfx"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--play-dialog") && i + 1 < argc) { command = "play-dialog"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--play-movie") && i + 1 < argc) { command = "play-movie"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--list-movies")) command = "list-movies";
        else if (!std::strcmp(argv[i], "--convert") && i + 1 < argc) { command = "convert"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--convert-list")) command = "convert-list";
        else if (!std::strcmp(argv[i], "--whole-worlds")) g_fConvertWholeWorlds = true;
        else if (!std::strcmp(argv[i], "--world-unpack") && i + 2 < argc) { command = "world-unpack"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--world-pack") && i + 2 < argc) { command = "world-pack"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--world-check")) command = "world-check";
        else if (!std::strcmp(argv[i], "--ps2-formats")) g_fConvertPs2 = true;
        else if (!std::strcmp(argv[i], "--flac")) g_nConvertFlac = 1;
        else if (!std::strcmp(argv[i], "--no-flac")) g_nConvertFlac = 0;
        else if (!std::strcmp(argv[i], "--export-textures")) { g_fConvertTextures = true; fExportTextures = true; }
        else if (!std::strcmp(argv[i], "--no-export-textures")) g_fConvertTextures = false;
        else if (!std::strcmp(argv[i], "--dump-text") && i + 1 < argc) { command = "dump-text"; arg = argv[++i]; }
        // (languages, langstore.h) the shared languages folder; importing a disc's / an installation's languages into it
        else if (!std::strcmp(argv[i], "--languages-dir") && i + 1 < argc) { languagesDir = argv[++i]; fLanguagesGiven = true; }
        else if (!std::strcmp(argv[i], "--import-languages") && i + 1 < argc) { command = "import-languages"; limport.dirOut = argv[++i]; }
        else if (!std::strcmp(argv[i], "--move-languages")) limport.fMove = true;
        else if (!std::strcmp(argv[i], "--replace-languages")) limport.fReplace = true;
        else if (!std::strcmp(argv[i], "--only-language") && i + 1 < argc) limport.alangOnly.emplace_back(argv[++i]);
        else if (!std::strcmp(argv[i], "--list-languages")) command = "list-languages";
        else if (!std::strcmp(argv[i], "--language-selftest")) command = "language-selftest";
        else if (!std::strcmp(argv[i], "--check-language") && i + 1 < argc) { command = "check-language"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--import-ps3-languages") && i + 2 < argc) { command = "import-ps3-languages"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--dump-textures") && i + 2 < argc) { command = "dump-textures"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--ps3-hd-textures") && i + 2 < argc) { command = "ps3-hd-textures"; arg = argv[++i]; arg2 = argv[++i]; }
        else if (!std::strcmp(argv[i], "--ps3-hd-png")) fPs3HdPng = true;   // (--ps3-hd-textures: PNG files, not Textures.pak)
        else if (!std::strcmp(argv[i], "--phys-check"))  // physcheck.cpp: FUNC PREFIX [COUNT] (the rest of the line)
        {
            command = "phys-check";
            while (i + 1 < argc) physArgs.emplace_back(argv[++i]);
        }
        else if (!std::strcmp(argv[i], "--view-movie") && i + 1 < argc) { command = "view-movie"; arg = argv[++i]; }
        else if (!std::strcmp(argv[i], "--song") && i + 1 < argc) idSong = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--stem") && i + 1 < argc) istem = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--seconds") && i + 1 < argc) tSeconds = std::atof(argv[++i]);
        else rest.emplace_back(argv[i]);
    }
    if (filter != -2) g_nFilterCur = filter;  // (--test-load)
    cane::configureRuntime(rest);
    if (command && !std::strcmp(command, "test-load")) return TestLoad(arg, arg2, fVerbose);
    if (command && !std::strcmp(command, "splice-selftest")) return SpliceSelfTestCommand();
    // (worldparts.h: a world's parts packed into one file: no game data needed)
    if (command && !std::strcmp(command, "world-pack")) return WorldPackCommand(arg, arg2);
    if (command && !std::strcmp(command, "action-input-selftest")) return sly2actions::SelfTest();
    if (command && !std::strcmp(command, "settings-selftest")) { int SettingsSelfTest(); return SettingsSelfTest(); }   // (settings_test.cpp)
    // (platform/renderer_choice.h: Auto / Vulkan / OpenGL, the fallback's start marker; no GPU needed)
    if (command && !std::strcmp(command, "renderer-selftest"))
        return cane::renderer::selfTest([](const char* sz) { RENDERER r; return FParseRenderer(sz, &r) ? int(r) : -1; });
    if (command && !std::strcmp(command, "rumble-selftest")) return RumbleSelfTestCommand();
    if (command && !std::strcmp(command, "language-selftest")) return LanguageSelfTest();
    // (audio.h, notes/AUDIO_2026-11-10.md) the devices by name, their fallback / recovery, the USB headset's microphone
    if (command && !std::strcmp(command, "audio-selftest")) { int AudioSelfTest(const char*); return AudioSelfTest(arg ? arg : ""); }
    if (command && !std::strcmp(command, "list-audio-devices"))
    {
        const cane::audio::DeviceList list = ListAudioDevices();
        for (const std::string& n : list.outputs) std::printf("output: %s\n", n.c_str());
        for (const std::string& n : list.inputs) std::printf("input: %s\n", n.c_str());
        return list.available ? 0 : 1;
    }
    std::string error;
    // the mods folder: --mods DIR, SLY2_MODS, else <user dir>/Mods; empty: none
    if (!fModsGiven)
    {
        if (const char* sz = std::getenv("SLY2_MODS")) modsDir = sz;
        else modsDir = cane::utf8(cane::userDirectory() / "Mods");
    }
    g_disc.SetModsDirectory(modsDir);
    SetTexturePackDirectory(texturePack);
    if (command && !std::strcmp(command, "texcache-selftest")) return TextureCacheSelfTest(arg);
    if (command && !std::strcmp(command, "clear-texture-cache")) return ClearTextureCacheCommand();
    if (command && !std::strcmp(command, "build-texture-cache")) return BuildTextureCacheCommand();
    // the shared languages folder (langstore.h): --languages-dir DIR, SLY2_LANGUAGES, else sly2-languages beside a
    // converted installation (the launcher's installations/sly2, installations/sly2-europe, ...); none for a disc image
    if (!fLanguagesGiven)
    {
        if (const char* sz = std::getenv("SLY2_LANGUAGES")) languagesDir = sz;
        else if (std::error_code ec; std::filesystem::is_directory(cane::path(DiscPath(disc)), ec))
        {
            // (the folder the installation's languages went to, installation.json "languages_dir"; else beside it)
            const auto dir = std::filesystem::absolute(cane::path(DiscPath(disc)));
            languagesDir = cane::utf8(dir.parent_path() / "sly2-languages");
            try
            {
                std::ifstream in(dir / "installation.json");
                const nlohmann::json j = in ? nlohmann::json::parse(in) : nlohmann::json();
                if (j.is_object() && j.contains("languages_dir") && j.at("languages_dir").is_string())
                    languagesDir = j.at("languages_dir").get<std::string>();
            }
            catch (...) {}
        }
    }
    g_disc.SetLanguagesDirectory(languagesDir);
    if (!g_disc.FOpen(DiscPath(disc), error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    InitLanguageStore();   // (langstore.h: the other regions' languages, imports, mods)
    InitLanguage();   // (region.h: the disc's languages, the PC's language)
    if (command && !std::strcmp(command, "list-languages")) return ListLanguagesCommand();
    if (command && !std::strcmp(command, "check-language")) return CheckLanguageCommand(arg);
    if (command && !std::strcmp(command, "import-ps3-languages"))
    {
        int ImportPs3LanguagesCommand(const std::string&, const std::string&, bool);   // ps3lang.cpp
        const int rc = ImportPs3LanguagesCommand(arg, arg2, limport.fReplace);
        std::fflush(stdout);
        std::_Exit(rc);
    }
    if (command && !std::strcmp(command, "import-languages"))
    {
        // (with --data-dir / --disc on the source; --move-languages: the installation's own files move into the folder)
        if (limport.fMove) limport.dirInstall = cane::utf8(std::filesystem::absolute(cane::path(DiscPath(disc))));
        const int rc = ImportLanguagesCommand(limport);
        std::fflush(stdout);
        std::fflush(stderr);
        std::_Exit(rc);
    }
    if (std::getenv("SLY2_PS3WORLD")) g_fPs3World = true;  // (exploration: a PS3 world through --load-world)

    if (command && !std::strcmp(command, "list-keys")) return ListKeys();
    if (command && !std::strcmp(command, "convert"))
    {
        // (the installer's converter: every file is written and closed by now; leave without running the static
        // destructors of the 44 worlds the texture export loaded, a Windows player's install failed there after
        // "converted ..." with std::bad_alloc)
        int rc = ConvertCommand(arg);
        // (languages, langstore.h) with --languages-dir: the installation's languages go into the shared folder (the
        // dialog lines, the movies' sound, the text), so every region's installation shares them; the converted
        // folder's manifest points there
        if (rc == 0 && fLanguagesGiven && !languagesDir.empty() && !g_fConvertPs2)
        {
            if (!g_disc.FOpen(arg, error)) { std::fprintf(stderr, "%s\n", error.c_str()); std::_Exit(1); }
            limport.dirOut = languagesDir;
            limport.dirInstall = cane::utf8(std::filesystem::absolute(cane::path(arg)));
            limport.fMove = true;
            limport.szProgress = "languages";
            rc = ImportLanguagesCommand(limport);
        }
        std::fflush(stdout);
        std::fflush(stderr);
        std::_Exit(rc);
    }
    // --export-textures without --convert: into the installation (or --out DIR); texmod.h
    if (!command && fExportTextures)
    {
        std::string dir = out;
        if (dir.empty())
        {
            const std::filesystem::path data = cane::path(DiscPath(disc));
            if (!std::filesystem::is_directory(data))
            {
                std::fprintf(stderr, "--export-textures: a disc image has no installation folder: give --out DIR\n");
                return 2;
            }
            dir = cane::utf8(data / "Textures");
        }
        return ExportTexturesCommand(dir);
    }
    if (command && !std::strcmp(command, "convert-list")) return ConvertListCommand();
    if (command && !std::strcmp(command, "world-unpack")) return WorldUnpackCommand(arg, arg2, filter == -2 ? -1 : filter);
    if (command && !std::strcmp(command, "world-check")) return WorldCheckCommand(DiscPath(disc));
    int DumpTextCommand(const std::string&);  // textmod.cpp
    if (command && !std::strcmp(command, "dump-text")) return DumpTextCommand(arg);
    int DumpTexturesCommand(const std::string&, const std::string&);  // texmod.cpp
    if (command && !std::strcmp(command, "dump-textures")) return DumpTexturesCommand(arg, arg2);
    int Ps3HdTexturesCommand(const std::string&, const std::string&, bool);  // ps3hd.cpp
    if (command && !std::strcmp(command, "ps3-hd-textures")) return Ps3HdTexturesCommand(arg, arg2, fPs3HdPng);
    int VtDumpCommand(const char*);  // vtaudit.cpp
    if (command && !std::strcmp(command, "vt-dump")) return VtDumpCommand(arg);
    if (command && !std::strcmp(command, "phys-check")) return PhysCheckMain(physArgs);
    if (command && !std::strcmp(command, "actor-check")) { InitClasses(); return ActorCheck(arg, cmRanges, g_ramPath); }
    if (command && !std::strcmp(command, "crv-check"))
    {
        InitClasses();
        return CrvCheck(arg, g_ramPath, go.world);
    }
    if (command && !std::strcmp(command, "cm-check"))
    {
        InitClasses();
        return CmCheck(arg, g_ramPath, cmRanges, fCmFree, fVerbose);
    }
    auto applyDisplayOverrides = [&]() {
        if (dispo.fAspect) g_display.aspect = dispo.aspect;
        if (dispo.internalHeight >= 0) g_display.internalHeight = dispo.internalHeight;
        if (dispo.frameRate >= 30) g_display.frameRate = dispo.frameRate;
        if (dispo.drawDistance > 0) g_display.drawDistance = dispo.drawDistance;
        if (dispo.vsync >= 0) g_display.fVsync = dispo.vsync != 0;
        if (dispo.wideBackgrounds >= 0) g_display.fWideBackgrounds = dispo.wideBackgrounds != 0;
        if (dispo.hqLogo >= 0) g_display.fHqLogo = dispo.hqLogo != 0;
        if (dispo.longShadows >= 0) g_display.fLongShadows = dispo.longShadows != 0;
        if (const char* psz = std::getenv("SLY2N_FASTSHADOWS")) g_display.fFastShadows = std::atoi(psz) != 0;
        if (dispo.fastShadows >= 0) g_display.fFastShadows = dispo.fastShadows != 0;
        if (dispo.msaa >= 0) g_display.msaaSamples = dispo.msaa > 1 ? std::min(dispo.msaa, 16) : 0;
        if (dispo.alphaCoverage >= 0) g_display.fAlphaCoverage = dispo.alphaCoverage != 0;
        if (dispo.postAa >= 0) g_display.postAa = std::clamp(dispo.postAa, 0, 1);
        if (dispo.upscaler >= 0) g_display.upscaler = std::clamp(dispo.upscaler, 0, 1);
        if (dispo.sharpness >= 0) g_display.sharpness = std::clamp(dispo.sharpness, 0, 100);
        if (dispo.aniso >= 1) g_display.anisotropy = std::clamp(dispo.aniso, 1, 16);
        if (dispo.bloom >= 0) g_display.bloom = std::clamp(dispo.bloom, 0, 100);
        if (dispo.grade >= 0) g_display.colorGrade = std::clamp(dispo.grade, 0, 2);
        if (dispo.vignette >= 0) g_display.vignette = std::clamp(dispo.vignette, 0, 100);
        if (dispo.outlines >= 0) g_display.outlines = std::clamp(dispo.outlines, 0, 2);
        if (dispo.ao >= 0) g_display.ambientOcclusion = std::clamp(dispo.ao, 0, 100);
        if (dispo.softShadows >= 0) g_display.softShadows = std::clamp(dispo.softShadows, 0, 2);
        // (character shadow maps: the flag, else the environment's SLY2N_SHADOWMAPS)
        {
            int c = dispo.shadowMaps;
            if (c < 0 && std::getenv("SLY2N_SHADOWMAPS")) c = std::atoi(std::getenv("SLY2N_SHADOWMAPS"));
#if !defined(__SWITCH__) && !defined(__APPLE__)
            if (c >= 0) g_display.shadowMaps = c > 0 ? 1 : 0;
#else
            (void)c;
#endif
        }
        // (world shadows: the flag, else the environment's SLY2N_WORLDSHADOWS)
        {
            int c = dispo.worldShadows;
            if (c < 0 && std::getenv("SLY2N_WORLDSHADOWS")) c = std::atoi(std::getenv("SLY2N_WORLDSHADOWS"));
#if !defined(__SWITCH__) && !defined(__APPLE__)
            if (c >= 0)
            {
                g_display.worldShadows = std::clamp(c, 0, 100);
                for (int& v : g_display.aWorldShadowsEpisode) v = -1;   // (the flag over the episodes' own settings too)
            }
#else
            (void)c;
#endif
        }
        // (character smoothing: the flags, else the environment's SLY2N_SMOOTH / SLY2N_SMOOTHSTRENGTH, e.g. through the launcher)
        {
            int c = dispo.smoothChars, g = dispo.smoothStrength;
            if (c < 0 && std::getenv("SLY2N_SMOOTH")) c = std::atoi(std::getenv("SLY2N_SMOOTH"));
            if (g < 0 && std::getenv("SLY2N_SMOOTHSTRENGTH")) g = std::atoi(std::getenv("SLY2N_SMOOTHSTRENGTH"));
#if !defined(__SWITCH__) && !defined(__APPLE__)
            if (c >= 0) g_display.smoothChars = c >= 2 ? std::min(c, 4) : 0;
            if (g >= 0) g_display.smoothStrength = std::clamp(g, 0, 100);
#else
            (void)c; (void)g;
#endif
        }
        if (dispo.window >= 0 && dispo.window <= 2) g_display.window = DISPWINDOW(dispo.window);
        if (fRendererArg) g_rendererWanted = rendererArg;
        if (dispo.msaa >= 0) g_display.msaaSamples = dispo.msaa > 1 ? dispo.msaa : 0;
    };
    applyDisplayOverrides();
    if (command && !std::strcmp(command, "view-world")) return ViewWorld(vo);
    if (command && !std::strcmp(command, "anim-test")) return AnimTestCommand(arg, argc, argv);  // animtest.cpp
    if (command && !std::strcmp(command, "anim-pose")) return AnimPoseCommand(arg, arg2, argc, argv);  // animref.cpp
    int AiFreeCommand(const char*, const char*, const char*, int, char**);  // animref.cpp
    if (command && !std::strcmp(command, "ai-free")) return AiFreeCommand(arg, arg2, argv[std::size_t(animRefB)], argc, argv);
    if (command && !std::strcmp(command, "anim-run")) return AnimRunCommand(arg, arg2, argv[std::size_t(animRefB)], argc, argv);
    if (command && !std::strcmp(command, "anim-ref")) return AnimRefCommand(arg, arg2, argv[std::size_t(animRefB)], argc, argv);
    if (command && !std::strcmp(command, "parse-splice")) return ParseSpliceCommand(arg, dirMaps, fVerbose);
    if (command && !std::strcmp(command, "eval-splice")) return EvalSpliceCommand(arg, dirMaps, fVerbose, out);
    if (command && !std::strcmp(command, "list-sounds")) return ListSoundsCommand(arg, dirMaps);
    if (command && !std::strcmp(command, "play-music")) return PlayMusicCommand(arg, dirMaps, idSong, tSeconds < 0 ? 30.0 : tSeconds, istem);
    if (command && !std::strcmp(command, "play-sfx")) return PlaySfxCommand(arg, dirMaps, idSong, tSeconds < 0 ? 30.0 : tSeconds);
    if (command && !std::strcmp(command, "play-dialog")) return PlayDialogCommand(arg, dirMaps, idSong, tSeconds < 0 ? 30.0 : tSeconds);
    if (command && !std::strcmp(command, "play-movie")) return PlayMovieCommand(arg, out, tSeconds < 0 ? 1e9 : tSeconds);
    if (command && !std::strcmp(command, "list-movies")) return ListMoviesCommand();
    if (command && !std::strcmp(command, "view-movie")) return ViewMovieCommand(arg, vo.screenshot, vo.tAnim, vo.width, vo.height);
    if (command && !std::strcmp(command, "dump-world"))
    {
        // VA of a key in the executable (0x2A37E8), or SECTOR:CB
        FK fk;
        if (arg[0] == 'w')  // ("wN": the world record N, as --load-world N)
        {
            InitClasses();
            int filterDefault = 0;
            std::string err;
            if (!FResolveWorld(arg + 1, fk, filterDefault, err)) { std::fprintf(stderr, "%s\n", err.c_str()); return 2; }
        }
        else if (const char* colon = std::strchr(arg, ':'))
        {
            fk.isector = static_cast<uint32_t>(std::strtoul(arg, nullptr, 0));
            fk.cb = static_cast<uint32_t>(std::strtoul(colon + 1, nullptr, 0));
        }
        else fk = FkFromRecord(g_disc.PbElf(static_cast<uint32_t>(std::strtoul(arg, nullptr, 0)), 0x40));
        return DumpWorld(fk, out);
    }
    if (command && !std::strcmp(command, "load-world"))
    {
        InitClasses();
        // W: a world record index (0..43; the records come from the boot world), or "boot" (id 93) / "frontend"
        // (id 57), the two worlds keyed in the executable.
        const std::string w = arg;
        FK fk;
        int filterDefault = 0;
        std::string err;
        if (!FResolveWorld(w, fk, filterDefault, err))
        {
            std::fprintf(stderr, "%s\n", err.c_str());
            return err.find("nothing to load") != std::string::npos ? 0 : 2;
        }
        auto psw = std::make_unique<SW>();
        psw->filter = filter != -2 ? filter : filterDefault;
        std::size_t cbRead = 0, cbFile = 0;
        const auto t0 = std::chrono::steady_clock::now();
        const bool fOk = FLoadWorldFile(psw.get(), fk, trace, &cbRead, &cbFile);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::fprintf(stderr,
                     "world %s (id %u, filter %d): %s, read %zu bytes of %zu, %zu objects (%d loaded, %d filtered out, "
                     "%d missions kept, shared (k -1/-2) %d/%d skipped %d, %d proxies, %d size mismatches), %zu groups, %.0f ms\n",
                     w.c_str(), fk.id, psw->filter, fOk ? "loaded" : "FAILED", cbRead, cbFile,
                     psw->aploAll.size(), g_brxstats.cobj, g_brxstats.cskipFilter, g_brxstats.cmission,
                     g_brxstats.cshared1, g_brxstats.cshared2, g_brxstats.cskipShared, g_brxstats.cproxy,
                     g_brxstats.ccbMismatch, psw->awe.size(), ms);
        {
            std::size_t cframe = 0;
            for (const auto& plo : psw->aploAll) cframe += plo->pframe != nullptr;
            std::fprintf(stderr, "%zu objects with a splice frame\n", cframe);
        }
        if (const char* pszOid = std::getenv("SLY2_OWNER_OF"))
        {
            const OID oid = std::atoi(pszOid);
            for (const auto& plo : psw->aploAll)
                for (LO* pc : plo->aploOwned)
                    if (pc->oid == oid)
                        std::fprintf(stderr, "oid %d (%s) owned by %d (%s), clone %d\n", oid, g_acls[pc->Cid()].name, plo->oid,
                                     g_acls[plo->Cid()].name, plo->iclone);
        }
        if (!dumpXf.empty())
            if (FILE* pf = std::fopen(dumpXf.c_str(), "w")) { DumpXfs(psw.get(), pf); std::fclose(pf); }
        if (fDumpObjects)
        {
            FILE* pf = dumpObjects.empty() ? stdout : std::fopen(dumpObjects.c_str(), "w");
            if (pf)
            {
                DumpObjects(psw.get(), pf);
                if (pf != stdout) std::fclose(pf);
            }
        }
        if (std::getenv("SLY2N_GUARDSURVEY")) SurveyGuards(psw.get(), stdout);   // (PC debug: pcguard.h)
        return fOk ? 0 : 1;
    }
    if (!command)
    {
        // the launcher's start (--data-dir, no --world and no harness): the disc's boot sequence (logo, title,
        // menus) with the user's own cards only
        if (!fWorldGiven && !cane::dataOverride.empty() && go.slyStart.empty() && go.gangStart.empty() && go.frameDump.empty())
        {
            go.world = "boot";
            g_fDevCard = false;
        }
        // the game (default: the Paris hub): the PC options from <user-dir>/Settings.ini
        if (!go.fHeadless)
        {
            std::string message;
            FLoadDisplaySettings(cane::userDirectory(), &message);
            std::printf("settings: %s\n", message.c_str());
            ApplyLanguageSetting(g_saveopts.language);   // (region.h: Settings.ini's Language)
            ApplyVoiceLanguageSetting(g_saveopts.voiceLanguage);   // (Voices: "" the same as the text)
            // the debug keys and the debug menu: the launcher's Settings > Advanced > Debug mode (<user-dir>/Debug
            // Mode.ini, which the launcher copies there at each start; not headless, where SLY2N_PCOPT=debugkeys=1)
            void ApplyPcDebugMode();   // pcinput.h
            ApplyPcDebugMode();
        }
        StartTextureMods();   // (texmod.h: the replacement textures' folders listed beside the start)
        applyDisplayOverrides();
        {
            void ApplyPcInputEnv();   // pcinput.h (tests: SLY2N_PCOPT)
            ApplyPcInputEnv();
        }
        (void)fGame;
        go.screenshot = vo.screenshot;
        go.camera = vo.camera;
        go.cameraRam = vo.cameraRam;
        go.width = vo.width;
        go.height = vo.height;
        go.loadmaps = vo.loadmaps;
        for (JOYPRESS& press : go.apress) press.frame -= go.vbBase;  // (--press-vblank-base: the reference's vblanks)
        return RunGame(go);
    }
    std::fprintf(stderr,
                 "usage: Sly2-Release [--disc disc.iso | --data-dir dir] --list-keys | --dump-world VA|SECTOR:CB [--out file]\n"
                 "       | --load-world W|boot|frontend [--filter N] [--load-trace map.txt] [--dump-objects [file]]\n"
                 "       | --parse-splice W | --eval-splice W [--maps dir] [-v] | --splice-selftest | --rumble-selftest | --action-input-selftest | --settings-selftest | --renderer-selftest\n"
                 "       | --list-sounds W | --play-music W [--song ID] [--stem 0|1|2] | --play-sfx W [--song SOUNDID] | --play-dialog W [--song ID]\n"
                 "       | --list-movies | --play-movie ID [--out frames-dir] [--seconds T]   (W: boot, frontend, a world record 2..43, SECTOR:CB)\n"
                 "       | --convert DIR [--no-export-textures] | --export-textures [--out DIR] | --dump-textures DIR W\n");
    return 2;
}

#ifdef __SWITCH__
#undef main
#include "convert.h"
#include "../platform/games.h"
#include "../platform/switch/installer.h"
#include <sys/stat.h>
namespace
{
bool FInstalled(const std::string& data)
{
    struct stat st{};
    return stat((data + "/extraction_manifest.json").c_str(), &st) == 0 && S_ISREG(st.st_mode);
}
// The installer's job (platform/switch/installer.h): the disc converted as --convert does (convert.cpp), WAV audio
// (no FLAC encoding on the console's CPU) and no texture dump. Reading the worlds is the first fifth of the bar.
const CaneSwitch::InstallJob s_install = {
    int(cane::GameId::Sly2),
    "Select a Sly 2: Band of Thieves ISO or CHD (USA, Europe or Japan).",
    [](const std::string& iso, const std::string& out, const CaneSwitch::InstallProgress& progress) {
        return CaneConvertDisc(iso, out, [&progress](std::size_t done, std::size_t total, const char* stage, const char* file) {
            const std::string s = stage ? stage : "";
            float fraction = total ? float(done) / float(total) : 0.0f;
            if (s == "Reading the worlds") fraction *= 0.2f;
            else if (s == "Writing the game files") fraction = 0.2f + 0.8f * fraction;
            else fraction = 0.0f;
            return progress(fraction, s, file ? file : "");
        });
    },
    nullptr, nullptr,
    true,   // (the conversion loaded every world: the game starts in a fresh process)
};
}
// Sly 2 in SafeHouse.nro (platform/switch/runtime.h): the launcher starts it with CaneSwitch::RunGame (the first-boot
// installer, then Sly2Main with the installation and the user folder, as the PC launcher starts it). The only global
// symbol of the game's object (cmake/Switch.cmake).
extern "C" const CaneSwitch::Game cane_game_sly2;
const CaneSwitch::Game cane_game_sly2 = {"sly2", "Sly 2: Band of Thieves", FInstalled, &s_install, Sly2Main};
#endif
