// Modified 2026-12-29..2026-12-31 by Schryzon (Boss Mode Fork of krixsan/Sengoku-Basara-2-Heroes-Port-PC, GPL-3.0):
// Added Sengoku Obsidian/Gold/Crimson F1 theme, 5-difficulty Boss Mode tab (with Maximum), Boss form parity, R2 Lock-On settings, and GPL-3.0 credits.
#include "ps2_debug_panel.h"
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "ps2_log.h"
#include "runtime/ee_scheduler.h"
#include "runtime/basara_settings.h"
#include "runtime/basara_controls.h"
#include "runtime/ps2_wasapi_audio.h"
#include "runtime/gs/gs_dump.h"
#include "runtime/gs/gs_texture_replacements.h"
#include "runtime/mod_loader.h"
#include "runtime/subtitle_overlay.h"
#include "runtime/combat_sandbox.h"
#include "runtime/basara_boss_mod.h"
#include "runtime/basara_remaster_r3.h"
#include "runtime/basara_replay_recorder.h"
#include "runtime/basara_dlss_probe.h"
#include "runtime/bug_catcher.h"
#include "runtime/ps2_pine_server.h"

void ps2SetPadRumbleEnabled(bool enabled);
void ps2SetPadP2UsesFirstGamepad(bool enabled);
void ps2SyncSelfModifiedCode(PS2Runtime *runtime, uint8_t *rdram);

#include <unordered_set>
#include "Kernel/Syscalls/Helpers/State.h"
#include "Kernel/Stubs/CD.h"
#include "Kernel/Stubs/MemoryCard.h"
#include "Kernel/Stubs/Pad.h"

#if defined(PS2X_ENABLE_DEBUG_UI) && !defined(PLATFORM_VITA)
#include "imgui.h"
#include "rlImGui.h"
#include "raylib.h"
#endif

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <exception>
#include <iomanip>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace
{
#if defined(PS2X_ENABLE_DEBUG_UI) && !defined(PLATFORM_VITA)
    inline const char *uiT(const char *id, const char *en)
    {
        return basara::settings::uiIndonesian() ? id : en;
    }

    const char *threadStatusName(EeThreadStatus status)
    {
        switch (status)
        {
        case EeThreadStatus::Running:
            return "RUN";
        case EeThreadStatus::Ready:
            return "READY";
        case EeThreadStatus::Waiting:
            return "WAIT";
        case EeThreadStatus::Suspended:
            return "SUSPEND";
        case EeThreadStatus::WaitingSuspended:
            return "WAITSUSP";
        case EeThreadStatus::Dormant:
            return "DORMANT";
        default:
            return "?";
        }
    }

    const char *waitTypeName(EeWaitReason waitType)
    {
        switch (waitType)
        {
        case EeWaitReason::None:
            return "NONE";
        case EeWaitReason::Sleep:
            return "SLEEP";
        case EeWaitReason::Semaphore:
            return "SEMA";
        case EeWaitReason::EventFlag:
            return "EVENT";
        case EeWaitReason::VSync:
            return "VSYNC";
        case EeWaitReason::External:
            return "EXTERNAL";
        case EeWaitReason::Mpeg:
            return "MPEG";
        default:
            return "?";
        }
    }

    std::string iopRpcSidName(const ps2x::iop::DebugSnapshot &snapshot, uint32_t sid)
    {
        for (const ps2x::iop::DebugService &service : snapshot.services)
        {
            if (service.active && std::find(service.sids.begin(), service.sids.end(), sid) !=
                service.sids.end())
            {
                return service.name;
            }
        }
        return {};
    }

    std::string pressedPadButtons(uint16_t activeLowButtons)
    {
        struct ButtonName
        {
            uint16_t mask;
            const char *name;
        };
        static constexpr ButtonName buttons[] = {
            {1u << 0, "Select"},
            {1u << 1, "L3"},
            {1u << 2, "R3"},
            {1u << 3, "Start"},
            {1u << 4, "Up"},
            {1u << 5, "Right"},
            {1u << 6, "Down"},
            {1u << 7, "Left"},
            {1u << 8, "L2"},
            {1u << 9, "R2"},
            {1u << 10, "L1"},
            {1u << 11, "R1"},
            {1u << 12, "Triangle"},
            {1u << 13, "Circle"},
            {1u << 14, "Cross"},
            {1u << 15, "Square"},
        };

        std::string out;
        for (const ButtonName &button : buttons)
        {
            if ((activeLowButtons & button.mask) == 0u)
            {
                if (!out.empty())
                {
                    out += ", ";
                }
                out += button.name;
            }
        }
        return out.empty() ? std::string("none") : out;
    }

    std::string rpcDebugFlags(uint32_t flags)
    {
        struct FlagName
        {
            uint32_t mask;
            const char *name;
        };
        static constexpr FlagName names[] = {
            {kSifRpcDebugFlagNowait, "nowait"},
            {kSifRpcDebugFlagHandledByHle, "hle"},
            {kSifRpcDebugFlagCallback, "callback"},
            {kSifRpcDebugFlagMissingClient, "bad-client"},
            {kSifRpcDebugFlagServerDispatch, "server"},
            {kSifRpcDebugFlagUnhandled, "unhandled"},
            {kSifRpcDebugFlagFallbackCopy, "fallback-copy"},
            {kSifRpcDebugFlagFallbackZero, "fallback-zero"},
        };

        std::string out;
        for (const FlagName &name : names)
        {
            if ((flags & name.mask) != 0u)
            {
                if (!out.empty())
                {
                    out += ",";
                }
                out += name.name;
            }
        }
        return out;
    }

    std::string rpcPreviewBytes(const uint8_t *bytes, uint32_t count)
    {
        if (!bytes || count == 0u)
        {
            return "";
        }

        std::string out;
        char item[4] = {};
        for (uint32_t i = 0; i < count; ++i)
        {
            std::snprintf(item, sizeof(item), "%02X", bytes[i]);
            if (!out.empty())
            {
                out.push_back(' ');
            }
            out += item;
        }
        return out;
    }

    template <typename T>
    bool readGuestObjectNoThrow(uint8_t *rdram, uint32_t addr, T &out)
    {
        if (!rdram || addr == 0u)
        {
            return false;
        }

        uint8_t *ptr = getMemPtr(rdram, addr);
        if (!ptr)
        {
            return false;
        }

        std::memcpy(&out, ptr, sizeof(T));
        return true;
    }

    const char *primTypeName(GSPrimType type)
    {
        switch (type)
        {
        case GS_PRIM_POINT:
            return "POINT";
        case GS_PRIM_LINE:
            return "LINE";
        case GS_PRIM_LINESTRIP:
            return "LINE_STRIP";
        case GS_PRIM_TRIANGLE:
            return "TRI";
        case GS_PRIM_TRISTRIP:
            return "TRI_STRIP";
        case GS_PRIM_TRIFAN:
            return "TRI_FAN";
        case GS_PRIM_SPRITE:
            return "SPRITE";
        default:
            return "?";
        }
    }

    const char *gsDebugEventKindName(GSDebugEventKind kind)
    {
        switch (kind)
        {
        case GSDebugEventKind::GifTag:
            return "GIF";
        case GSDebugEventKind::Register:
            return "REG";
        case GSDebugEventKind::Draw:
            return "DRAW";
        case GSDebugEventKind::Transfer:
            return "XFER";
        case GSDebugEventKind::Present:
            return "PRESENT";
        default:
            return "?";
        }
    }

    const char *gifFormatName(uint8_t flg)
    {
        switch (flg)
        {
        case GIF_FMT_PACKED:
            return "PACKED";
        case GIF_FMT_REGLIST:
            return "REGLIST";
        case GIF_FMT_IMAGE:
            return "IMAGE";
        case GIF_FMT_DISABLED:
            return "DISABLED";
        default:
            return "?";
        }
    }

    const char *gsRegName(uint8_t reg)
    {
        switch (reg)
        {
        case GS_REG_PRIM:
            return "PRIM";
        case GS_REG_RGBAQ:
            return "RGBAQ";
        case GS_REG_ST:
            return "ST";
        case GS_REG_UV:
            return "UV";
        case GS_REG_XYZF2:
            return "XYZF2";
        case GS_REG_XYZ2:
            return "XYZ2";
        case GS_REG_TEX0_1:
            return "TEX0_1";
        case GS_REG_TEX0_2:
            return "TEX0_2";
        case GS_REG_CLAMP_1:
            return "CLAMP_1";
        case GS_REG_CLAMP_2:
            return "CLAMP_2";
        case GS_REG_XYZF3:
            return "XYZF3";
        case GS_REG_XYZ3:
            return "XYZ3";
        case GS_REG_TEX1_1:
            return "TEX1_1";
        case GS_REG_TEX1_2:
            return "TEX1_2";
        case GS_REG_TEX2_1:
            return "TEX2_1";
        case GS_REG_TEX2_2:
            return "TEX2_2";
        case GS_REG_XYOFFSET_1:
            return "XYOFFSET_1";
        case GS_REG_XYOFFSET_2:
            return "XYOFFSET_2";
        case GS_REG_PRMODECONT:
            return "PRMODECONT";
        case GS_REG_PRMODE:
            return "PRMODE";
        case GS_REG_TEXCLUT:
            return "TEXCLUT";
        case GS_REG_TEXA:
            return "TEXA";
        case GS_REG_SCISSOR_1:
            return "SCISSOR_1";
        case GS_REG_SCISSOR_2:
            return "SCISSOR_2";
        case GS_REG_ALPHA_1:
            return "ALPHA_1";
        case GS_REG_ALPHA_2:
            return "ALPHA_2";
        case GS_REG_TEST_1:
            return "TEST_1";
        case GS_REG_TEST_2:
            return "TEST_2";
        case GS_REG_FBA_1:
            return "FBA_1";
        case GS_REG_FBA_2:
            return "FBA_2";
        case GS_REG_FRAME_1:
            return "FRAME_1";
        case GS_REG_FRAME_2:
            return "FRAME_2";
        case GS_REG_ZBUF_1:
            return "ZBUF_1";
        case GS_REG_ZBUF_2:
            return "ZBUF_2";
        case GS_REG_BITBLTBUF:
            return "BITBLTBUF";
        case GS_REG_TRXPOS:
            return "TRXPOS";
        case GS_REG_TRXREG:
            return "TRXREG";
        case GS_REG_TRXDIR:
            return "TRXDIR";
        case GS_REG_HWREG:
            return "HWREG";
        case GS_REG_SIGNAL:
            return "SIGNAL";
        case GS_REG_FINISH:
            return "FINISH";
        case GS_REG_LABEL:
            return "LABEL";
        default:
            return "?";
        }
    }

    void textHex32(const char *label, uint32_t value)
    {
        ImGui::Text("%s: 0x%08X", label, value);
    }

    void textHex64(const char *label, uint64_t value)
    {
        ImGui::Text("%s: 0x%016llX", label, static_cast<unsigned long long>(value));
    }

    uint32_t readGuestU32NoThrow(uint8_t *rdram, uint32_t addr)
    {
        if (!rdram || addr == 0u)
        {
            return 0u;
        }

        uint8_t *ptr = getMemPtr(rdram, addr);
        if (!ptr)
        {
            return 0u;
        }

        uint32_t value = 0u;
        std::memcpy(&value, ptr, sizeof(value));
        return value;
    }

    std::string pathToString(const std::filesystem::path &path)
    {
        if (path.empty())
        {
            return std::string("<empty>");
        }
        return path.string();
    }

    void textPath(const char *label, const std::filesystem::path &path)
    {
        const std::string value = pathToString(path);
        ImGui::Text("%s: %s", label, value.c_str());
    }

    std::filesystem::path makeDebugDumpPath(const char *name, uint32_t frameIndex)
    {
        static uint32_t s_dumpCounter = 0u;
        std::filesystem::path dir = basara::recomp_launcher::dataPath("ps2_debug_dumps");
        if (dir == "ps2_debug_dumps")
            dir = std::filesystem::current_path() / "ps2_debug_dumps";
        std::filesystem::create_directories(dir);

        char fileName[128]{};
        std::snprintf(fileName,
                      sizeof(fileName),
                      "%s_frame_%08X_%04u.txt",
                      name,
                      frameIndex,
                      ++s_dumpCounter);
        return dir / fileName;
    }

    void dumpGsContext(std::ostream &out, const char *label, const GSContext &ctx)
    {
        out << label << "\n";
        out << "  FRAME  fbp=" << ctx.frame.fbp
            << " fbw=" << static_cast<unsigned int>(ctx.frame.fbw)
            << " psm=0x" << std::hex << static_cast<unsigned int>(ctx.frame.psm)
            << " fbmsk=0x" << ctx.frame.fbmsk << std::dec << "\n";
        out << "  ZBUF   zbp=" << ctx.zbuf.zbp
            << " psm=0x" << std::hex << static_cast<unsigned int>(ctx.zbuf.psm) << std::dec
            << " zmask=" << (ctx.zbuf.zmask ? 1u : 0u) << "\n";
        out << "  SCISSOR x=" << ctx.scissor.x0 << ".." << ctx.scissor.x1
            << " y=" << ctx.scissor.y0 << ".." << ctx.scissor.y1 << "\n";
        out << "  TEX0   tbp0=" << ctx.tex0.tbp0
            << " tbw=" << static_cast<unsigned int>(ctx.tex0.tbw)
            << " psm=0x" << std::hex << static_cast<unsigned int>(ctx.tex0.psm) << std::dec
            << " size=" << (1u << ctx.tex0.tw) << "x" << (1u << ctx.tex0.th)
            << " tcc=" << static_cast<unsigned int>(ctx.tex0.tcc)
            << " tfx=" << static_cast<unsigned int>(ctx.tex0.tfx)
            << " cbp=" << ctx.tex0.cbp
            << " cpsm=0x" << std::hex << static_cast<unsigned int>(ctx.tex0.cpsm) << std::dec
            << " csm=" << static_cast<unsigned int>(ctx.tex0.csm)
            << " csa=" << static_cast<unsigned int>(ctx.tex0.csa)
            << " cld=" << static_cast<unsigned int>(ctx.tex0.cld) << "\n";
        out << "  XYOFFSET ofx=" << ctx.xyoffset.ofx << " ofy=" << ctx.xyoffset.ofy << "\n";
        out << "  TEST   0x" << std::hex << std::setw(16) << std::setfill('0') << ctx.test << std::setfill(' ') << std::dec
            << " ATE=" << ((ctx.test >> 0) & 1ull)
            << " ATST=" << ((ctx.test >> 1) & 7ull)
            << " AREF=0x" << std::hex << ((ctx.test >> 4) & 0xffull) << std::dec
            << " AFAIL=" << ((ctx.test >> 12) & 3ull)
            << " DATE=" << ((ctx.test >> 14) & 1ull)
            << " DATM=" << ((ctx.test >> 15) & 1ull)
            << " ZTE=" << ((ctx.test >> 16) & 1ull)
            << " ZTST=" << ((ctx.test >> 17) & 3ull) << "\n";
        out << "  ALPHA  0x" << std::hex << std::setw(16) << std::setfill('0') << ctx.alpha << std::setfill(' ') << std::dec << "\n";
        out << "  TEX1   0x" << std::hex << std::setw(16) << std::setfill('0') << ctx.tex1 << std::setfill(' ') << std::dec << "\n";
        out << "  CLAMP  0x" << std::hex << std::setw(16) << std::setfill('0') << ctx.clamp << std::setfill(' ') << std::dec << "\n";
        out << "  FBA    0x" << std::hex << std::setw(16) << std::setfill('0') << ctx.fba << std::setfill(' ') << std::dec << "\n";
    }

    bool writeGsDebugDump(const std::filesystem::path &path,
                          const GSRegisters &regs,
                          const GSDebugSnapshot &gs,
                          const std::vector<GSDebugHistoryEntry> &history,
                          bool currentFrameOnly,
                          bool drawsOnly,
                          uint32_t latestFrame,
                          std::string &error)
    {
        try
        {
            std::filesystem::create_directories(path.parent_path());
            std::ofstream out(path, std::ios::out | std::ios::trunc);
            if (!out)
            {
                error = "failed to open output file";
                return false;
            }

            out << "PS2 Runtime GS debug dump\n";
            out << "path: " << path.string() << "\n";
            out << "latestFrame: " << latestFrame << "\n";
            out << "filters: currentFrameOnly=" << (currentFrameOnly ? 1u : 0u)
                << " drawsOnly=" << (drawsOnly ? 1u : 0u) << "\n\n";

            out << "[GS private registers]\n";
            out << std::hex << std::setfill('0');
            out << "PMODE    0x" << std::setw(16) << regs.pmode << "\n";
            out << "SMODE2   0x" << std::setw(16) << regs.smode2 << "\n";
            out << "DISPFB1  0x" << std::setw(16) << regs.dispfb1 << "\n";
            out << "DISPLAY1 0x" << std::setw(16) << regs.display1 << "\n";
            out << "DISPFB2  0x" << std::setw(16) << regs.dispfb2 << "\n";
            out << "DISPLAY2 0x" << std::setw(16) << regs.display2 << "\n";
            out << "BGCOLOR  0x" << std::setw(16) << regs.bgcolor << "\n";
            out << "CSR      0x" << std::setw(16) << regs.csr.load() << "\n";
            out << "IMR      0x" << std::setw(16) << regs.imr << "\n";
            out << "BUSDIR   0x" << std::setw(16) << regs.busdir << "\n";
            out << "SIGLBLID 0x" << std::setw(16) << regs.siglblid << "\n\n";
            out << std::dec << std::setfill(' ');

            out << "[GS draw state]\n";
            out << "PRIM type=" << primTypeName(gs.prim.type)
                << " iip=" << gs.prim.iip
                << " tme=" << gs.prim.tme
                << " fge=" << gs.prim.fge
                << " abe=" << gs.prim.abe
                << " aa1=" << gs.prim.aa1
                << " fst=" << gs.prim.fst
                << " ctxt=" << gs.prim.ctxt
                << " fix=" << gs.prim.fix << "\n";
            out << "TEXA ta0=0x" << std::hex << static_cast<unsigned int>(gs.texa.ta0) << std::dec
                << " aem=" << (gs.texa.aem ? 1u : 0u)
                << " ta1=0x" << std::hex << static_cast<unsigned int>(gs.texa.ta1) << std::dec
                << " TEXCLUT cbw=" << gs.texclut.cbw
                << " cou=" << gs.texclut.cou
                << " cov=" << gs.texclut.cov << "\n";
            out << "BITBLT sbp=" << gs.bitbltbuf.sbp
                << " sbw=" << gs.bitbltbuf.sbw
                << " spsm=0x" << std::hex << static_cast<unsigned int>(gs.bitbltbuf.spsm) << std::dec
                << " dbp=" << gs.bitbltbuf.dbp
                << " dbw=" << gs.bitbltbuf.dbw
                << " dpsm=0x" << std::hex << static_cast<unsigned int>(gs.bitbltbuf.dpsm) << std::dec << "\n";
            out << "TRXPOS ss=(" << gs.trxpos.ssax << "," << gs.trxpos.ssay << ")"
                << " ds=(" << gs.trxpos.dsax << "," << gs.trxpos.dsay << ")"
                << " dir=" << gs.trxpos.dir
                << " TRXREG=" << gs.trxreg.rrw << "x" << gs.trxreg.rrh
                << " TRXDIR=" << gs.trxdir
                << " copied=" << gs.transferCopiedPixels << "/" << gs.transferTotalPixels
                << " at=(" << gs.transferX << "," << gs.transferY << ")\n";
            out << "Host presentation has=" << (gs.hasHostPresentationFrame ? 1u : 0u)
                << " size=" << gs.hostPresentationWidth << "x" << gs.hostPresentationHeight
                << " displayFbp=" << gs.hostPresentationDisplayFbp
                << " sourceFbp=" << gs.hostPresentationSourceFbp
                << " preferred=" << (gs.hostPresentationUsedPreferred ? 1u : 0u)
                << " lastDisplayBaseBytes=0x" << std::hex << gs.lastDisplayBaseBytes << std::dec
                << " localToHostPending=" << gs.localToHostPendingBytes << "\n";
            out << "Preferred source has=" << (gs.hasPreferredDisplaySource ? 1u : 0u)
                << " frame fbp=" << gs.preferredDisplaySourceFrame.fbp
                << " fbw=" << gs.preferredDisplaySourceFrame.fbw
                << " psm=0x" << std::hex << static_cast<unsigned int>(gs.preferredDisplaySourceFrame.psm) << std::dec
                << " destFbp=" << gs.preferredDisplayDestFbp << "\n\n";

            out << "[GS context state]\n";
            dumpGsContext(out, "Context 0", gs.ctx[0]);
            dumpGsContext(out, "Context 1", gs.ctx[1]);
            out << "\n";

            out << "[GS history]\n";
            out << "seq\tframe\ttick\tkind\tprim\tctx\tframe\tzbuf\ttest\talpha\ttex0\txy\tz\ta\tdetail\tpresent\n";
            for (auto it = history.rbegin(); it != history.rend(); ++it)
            {
                const GSDebugHistoryEntry &row = *it;
                if (currentFrameOnly && row.frameIndex != latestFrame)
                {
                    continue;
                }
                if (drawsOnly && row.kind != GSDebugEventKind::Draw)
                {
                    continue;
                }

                out << row.seq << '\t'
                    << row.frameIndex << '\t'
                    << row.vsyncTick << '\t'
                    << gsDebugEventKindName(row.kind) << '\t'
                    << primTypeName(row.prim.type) << '\t'
                    << (row.prim.ctxt ? 1u : 0u) << '\t'
                    << "fbp=" << row.frame.fbp << "/fbw=" << static_cast<unsigned int>(row.frame.fbw) << "/psm=0x" << std::hex << static_cast<unsigned int>(row.frame.psm) << std::dec << '\t'
                    << "zbp=" << row.zbuf.zbp << "/psm=0x" << std::hex << static_cast<unsigned int>(row.zbuf.psm) << std::dec << "/m=" << (row.zbuf.zmask ? 1u : 0u) << '\t'
                    << "0x" << std::hex << row.test << std::dec << '\t'
                    << "0x" << std::hex << row.alpha << std::dec << '\t'
                    << "tbp=" << row.tex0.tbp0 << "/psm=0x" << std::hex << static_cast<unsigned int>(row.tex0.psm) << std::dec << "/size=" << (1u << row.tex0.tw) << "x" << (1u << row.tex0.th) << "/cbp=" << row.tex0.cbp << '\t';

                if (row.kind == GSDebugEventKind::Draw)
                {
                    out << row.xMin << ".." << row.xMax << "/" << row.yMin << ".." << row.yMax << '\t'
                        << row.zMin << ".." << row.zMax << '\t'
                        << static_cast<unsigned int>(row.aMin) << ".." << static_cast<unsigned int>(row.aMax) << '\t';
                }
                else
                {
                    out << "-\t-\t-\t";
                }

                if (row.kind == GSDebugEventKind::GifTag)
                {
                    out << gifFormatName(row.gifFlg) << " nloop=" << row.gifNloop << " nreg=" << row.gifNreg << " size=" << row.gifSizeBytes;
                }
                else if (row.kind == GSDebugEventKind::Register)
                {
                    out << gsRegName(row.reg) << "(0x" << std::hex << static_cast<unsigned int>(row.reg) << ")=0x" << row.regValue << std::dec;
                }
                else if (row.kind == GSDebugEventKind::Transfer)
                {
                    out << "TRXDIR=" << row.trxdir << " " << row.trxreg.rrw << "x" << row.trxreg.rrh
                        << " pix=" << row.transferPixels << " sbp=" << row.bitbltbuf.sbp << " dbp=" << row.bitbltbuf.dbp;
                }
                else
                {
                    out << "-";
                }
                out << '\t';
                if (row.kind == GSDebugEventKind::Present)
                {
                    out << row.width << "x" << row.height
                        << " display=" << row.displayFbp
                        << " source=" << row.sourceFbp
                        << " pref=" << (row.usedPreferred ? 1u : 0u);
                }
                else
                {
                    out << "-";
                }
                out << '\n';
            }

            return true;
        }
        catch (const std::exception &ex)
        {
            error = ex.what();
            return false;
        }
    }

    void drawGsContext(const char *label, const GSContext &ctx)
    {
        if (!ImGui::TreeNode(label))
        {
            return;
        }

        ImGui::Text("FRAME fbp=%u fbw=%u psm=0x%02X fbmsk=0x%08X",
                    ctx.frame.fbp,
                    ctx.frame.fbw,
                    static_cast<unsigned int>(ctx.frame.psm),
                    ctx.frame.fbmsk);
        ImGui::Text("ZBUF  zbp=%u psm=0x%02X zmask=%u",
                    ctx.zbuf.zbp,
                    static_cast<unsigned int>(ctx.zbuf.psm),
                    ctx.zbuf.zmask ? 1u : 0u);
        ImGui::Text("SCISSOR x=%u..%u y=%u..%u",
                    ctx.scissor.x0,
                    ctx.scissor.x1,
                    ctx.scissor.y0,
                    ctx.scissor.y1);
        ImGui::Text("TEX0 tbp0=%u tbw=%u psm=0x%02X tw=%u th=%u tcc=%u tfx=%u cbp=%u cpsm=0x%02X csm=%u csa=%u cld=%u",
                    ctx.tex0.tbp0,
                    static_cast<unsigned int>(ctx.tex0.tbw),
                    static_cast<unsigned int>(ctx.tex0.psm),
                    static_cast<unsigned int>(ctx.tex0.tw),
                    static_cast<unsigned int>(ctx.tex0.th),
                    static_cast<unsigned int>(ctx.tex0.tcc),
                    static_cast<unsigned int>(ctx.tex0.tfx),
                    ctx.tex0.cbp,
                    static_cast<unsigned int>(ctx.tex0.cpsm),
                    static_cast<unsigned int>(ctx.tex0.csm),
                    static_cast<unsigned int>(ctx.tex0.csa),
                    static_cast<unsigned int>(ctx.tex0.cld));
        ImGui::Text("XYOFFSET ofx=%u ofy=%u", ctx.xyoffset.ofx, ctx.xyoffset.ofy);
        textHex64("TEST", ctx.test);
        ImGui::SameLine();
        ImGui::Text("ATE=%llu ATST=%llu AREF=0x%02llX AFAIL=%llu DATE=%llu DATM=%llu ZTE=%llu ZTST=%llu",
                    (ctx.test >> 0) & 1ull,
                    (ctx.test >> 1) & 7ull,
                    (ctx.test >> 4) & 0xffull,
                    (ctx.test >> 12) & 3ull,
                    (ctx.test >> 14) & 1ull,
                    (ctx.test >> 15) & 1ull,
                    (ctx.test >> 16) & 1ull,
                    (ctx.test >> 17) & 3ull);
        textHex64("ALPHA", ctx.alpha);
        textHex64("TEX1", ctx.tex1);
        textHex64("CLAMP", ctx.clamp);
        textHex64("FBA", ctx.fba);
        ImGui::TreePop();
    }

    void drawHexDump(uint8_t *rdram, uint32_t startAddr, uint32_t bytes)
    {
        bytes = std::clamp<uint32_t>(bytes, 16u, 0x1000u);
        const uint32_t alignedStart = startAddr & ~0x0fu;
        for (uint32_t off = 0u; off < bytes; off += 16u)
        {
            const uint32_t addr = alignedStart + off;
            uint8_t *ptr = getMemPtr(rdram, addr);
            if (!ptr)
            {
                ImGui::Text("%08X: <invalid>", addr);
                continue;
            }

            char hex[16 * 3 + 1]{};
            char ascii[17]{};
            for (uint32_t i = 0u; i < 16u; ++i)
            {
                const uint8_t b = ptr[i];
                std::snprintf(hex + i * 3, sizeof(hex) - i * 3, "%02X ", b);
                ascii[i] = (b >= 32u && b < 127u) ? static_cast<char>(b) : '.';
            }
            ImGui::Text("%08X: %s |%s|", addr, hex, ascii);
        }
    }

    void drawMipsStackWalkSection(PS2Runtime &runtime,
                                const char *title,
                                const char *tableId,
                                uint32_t targetPc,
                                uint32_t targetRa,
                                uint32_t targetSp,
                                uint32_t targetEntry,
                                float height)
    {
        const std::vector<ps2x::bug_catcher::MipsStackFrame> frames =
            ps2x::bug_catcher::walkMipsStack(runtime.memory().getRDRAM(), targetPc, targetRa, targetSp, targetEntry);
        ImGui::SeparatorText(title);
        ImGui::TextDisabled("Frames: %zu (PC=0x%08X RA=0x%08X SP=0x%08X Entry=0x%08X)",
                            frames.size(),
                            targetPc,
                            targetRa,
                            targetSp,
                            targetEntry);
        ImGui::SameLine();
        ImGui::PushID(tableId);
        if (ImGui::SmallButton("Copy Stack"))
        {
            std::ostringstream oss;
            for (size_t i = 0; i < frames.size(); ++i)
            {
                const auto &f = frames[i];
                oss << "#" << i
                    << " pc=0x" << std::hex << std::setw(8) << std::setfill('0') << f.pc
                    << " entry=0x" << std::setw(8) << f.entry
                    << " sp=0x" << std::setw(8) << f.sp
                    << " ra=0x" << std::setw(8) << f.ra
                    << std::dec << std::setfill(' ')
                    << " bytes=" << f.stackSize
                    << (f.guessedFromTable ? " [table]" : " [scan]") << "\n";
            }
            const std::string text = oss.str();
            ImGui::SetClipboardText(text.c_str());
        }
        ImGui::PopID();
        if (ImGui::BeginTable(tableId, 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0.0f, height)))
        {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 32.0f);
            ImGui::TableSetupColumn("PC");
            ImGui::TableSetupColumn("Entry");
            ImGui::TableSetupColumn("SP");
            ImGui::TableSetupColumn("Next RA");
            ImGui::TableSetupColumn("Frame");
            ImGui::TableHeadersRow();
            for (size_t i = 0; i < frames.size(); ++i)
            {
                const auto &f = frames[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%zu", i);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", f.pc);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X %s", f.entry, f.guessedFromTable ? "[T]" : "[S]");
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", f.sp);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", f.ra);
                ImGui::TableNextColumn();
                ImGui::Text("%d", f.stackSize);
            }
            ImGui::EndTable();
        }
    }

    void drawCpuTab(PS2Runtime &runtime, bool showRegisters)
    {
        const bool executingGuest = runtime.eeScheduler().isExecutingGuest();
        const EeKernelSnapshot schedulerSnapshot = runtime.eeScheduler().snapshot();
        const EeThreadSnapshot *selectedThread = nullptr;
        if (!executingGuest)
        {
            const auto running = std::find_if(schedulerSnapshot.threads.begin(),
                                              schedulerSnapshot.threads.end(),
                                              [&](const EeThreadSnapshot &thread)
                                              { return thread.id == schedulerSnapshot.runningThreadId; });
            if (running != schedulerSnapshot.threads.end())
            {
                selectedThread = &*running;
            }
            else
            {
                const auto blocked = std::find_if(schedulerSnapshot.threads.begin(),
                                                  schedulerSnapshot.threads.end(),
                                                  [](const EeThreadSnapshot &thread)
                                                  { return thread.status != EeThreadStatus::Dormant; });
                if (blocked != schedulerSnapshot.threads.end())
                {
                    selectedThread = &*blocked;
                }
                else if (!schedulerSnapshot.threads.empty())
                {
                    selectedThread = &schedulerSnapshot.threads.front();
                }
            }
        }

        const uint32_t pc = selectedThread ? selectedThread->pc : runtime.m_debugPc.load(std::memory_order_relaxed);
        const uint32_t ra = selectedThread ? selectedThread->ra : runtime.m_debugRa.load(std::memory_order_relaxed);
        const uint32_t sp = selectedThread ? selectedThread->sp : runtime.m_debugSp.load(std::memory_order_relaxed);
        const uint32_t gp = selectedThread ? selectedThread->contextGp : runtime.m_debugGp.load(std::memory_order_relaxed);

        ImGui::Text("Runtime: %s", runtime.isStopRequested() ? "stop requested" : "running");
        ImGui::Text("EE executor: %s", executingGuest ? "guest" : "scheduler");
        if (selectedThread)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(thread %d: %s/%s)", selectedThread->id, threadStatusName(selectedThread->status), waitTypeName(selectedThread->waitReason));
        }
        ImGui::Separator();
        textHex32("PC", pc);
        ImGui::SameLine();
        textHex32("RA", ra);
        textHex32("SP", sp);
        ImGui::SameLine();
        textHex32("GP", gp);

        if (ImGui::Button("Copy PC/RA/SP/GP"))
        {
            char buf[256]{};
            std::snprintf(buf, sizeof(buf), "pc=0x%08X ra=0x%08X sp=0x%08X gp=0x%08X", pc, ra, sp, gp);
            ImGui::SetClipboardText(buf);
        }

        drawMipsStackWalkSection(runtime,
                                 "MIPS Call Stack (MipsStackWalk)",
                                 "cpu_mips_stack",
                                 pc,
                                 ra,
                                 sp,
                                 selectedThread ? selectedThread->entry : 0u,
                                 150.0f);

        ImGui::TextDisabled("full context snapshot is best-effort while guest is running");

        if (showRegisters)
        {
            const R5900Context &cpu = runtime.cpu();
            if (ImGui::BeginTable("gpr", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
            {
                ImGui::TableSetupColumn("Reg");
                ImGui::TableSetupColumn("Lo32");
                ImGui::TableSetupColumn("Hi32[1]");
                ImGui::TableSetupColumn("Hi64[2:3]");
                ImGui::TableHeadersRow();
                for (int i = 0; i < 32; ++i)
                {
                    const uint32_t w0 = static_cast<uint32_t>(_mm_extract_epi32(cpu.r[i], 0));
                    const uint32_t w1 = static_cast<uint32_t>(_mm_extract_epi32(cpu.r[i], 1));
                    const uint32_t w2 = static_cast<uint32_t>(_mm_extract_epi32(cpu.r[i], 2));
                    const uint32_t w3 = static_cast<uint32_t>(_mm_extract_epi32(cpu.r[i], 3));
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("r%d", i);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", w0);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", w1);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X_%08X", w3, w2);
                }
                ImGui::EndTable();
            }

            ImGui::SeparatorText("COP0");
            ImGui::Text("Status=0x%08X Cause=0x%08X EPC=0x%08X Count=0x%08X Compare=0x%08X BadVAddr=0x%08X",
                        cpu.cop0_status,
                        cpu.cop0_cause,
                        cpu.cop0_epc,
                        cpu.cop0_count,
                        cpu.cop0_compare,
                        cpu.cop0_badvaddr);
        }
    }

    void drawThreadsTab(PS2Runtime &runtime)
    {
        const EeKernelSnapshot snapshot = runtime.eeScheduler().snapshot();
        ImGui::Text("Threads: %zu running=%d", snapshot.threads.size(), snapshot.runningThreadId);
        ImGui::Text("EE cycle: %llu  slice end: %llu  next event: %llu",
                    static_cast<unsigned long long>(snapshot.eeCycle),
                    static_cast<unsigned long long>(snapshot.sliceEndCycle),
                    static_cast<unsigned long long>(snapshot.nextEventCycle));
        static int s_inspectedThreadId = -1;
        if (ImGui::BeginTable("threads", 16, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, 220)))
        {
            ImGui::TableSetupColumn("Stack");
            ImGui::TableSetupColumn("ID");
            ImGui::TableSetupColumn("Status");
            ImGui::TableSetupColumn("Wait");
            ImGui::TableSetupColumn("WaitId");
            ImGui::TableSetupColumn("PC");
            ImGui::TableSetupColumn("RA");
            ImGui::TableSetupColumn("SP");
            ImGui::TableSetupColumn("Ctx GP");
            ImGui::TableSetupColumn("Entry");
            ImGui::TableSetupColumn("Stack");
            ImGui::TableSetupColumn("GP");
            ImGui::TableSetupColumn("Prio");
            ImGui::TableSetupColumn("Wake");
            ImGui::TableSetupColumn("Susp");
            ImGui::TableSetupColumn("Inv");
            ImGui::TableHeadersRow();
            for (const EeThreadSnapshot &row : snapshot.threads)
            {
                ImGui::PushID(row.id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const bool isInspected = (s_inspectedThreadId == row.id) ||
                                         (s_inspectedThreadId < 0 && row.id == snapshot.runningThreadId);
                if (ImGui::SmallButton(isInspected ? "[View]" : "View"))
                {
                    s_inspectedThreadId = row.id;
                }
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.id);
                ImGui::TableNextColumn();
                ImGui::Text("%s", threadStatusName(row.status));
                ImGui::TableNextColumn();
                ImGui::Text("%s", waitTypeName(row.waitReason));
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.waitId);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.pc);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.ra);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.sp);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.contextGp);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.entry);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X/%u", row.stack, row.stackSize);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.gp);
                ImGui::TableNextColumn();
                ImGui::Text("%d/%d", row.currentPriority, row.initialPriority);
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.wakeupCount);
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.suspendCount);
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.invocationDepth);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        const EeThreadSnapshot *inspectRow = nullptr;
        for (const EeThreadSnapshot &row : snapshot.threads)
        {
            if (row.id == s_inspectedThreadId)
            {
                inspectRow = &row;
                break;
            }
        }
        if (!inspectRow)
        {
            for (const EeThreadSnapshot &row : snapshot.threads)
            {
                if (row.id == snapshot.runningThreadId || (row.status != EeThreadStatus::Dormant && !inspectRow))
                {
                    inspectRow = &row;
                    if (row.id == snapshot.runningThreadId)
                        break;
                }
            }
        }
        if (inspectRow)
        {
            drawMipsStackWalkSection(runtime,
                                     "Selected Thread MIPS StackWalk",
                                     "thread_mips_stack",
                                     inspectRow->pc,
                                     inspectRow->ra,
                                     inspectRow->sp,
                                     inspectRow->entry,
                                     140.0f);
        }
    }

    void drawKernelTab(PS2Runtime &runtime)
    {
        const EeKernelSnapshot snapshot = runtime.eeScheduler().snapshot();
        ImGui::SeparatorText("Semaphores");
        {
            if (ImGui::BeginTable("semas", 7, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
            {
                ImGui::TableSetupColumn("ID");
                ImGui::TableSetupColumn("Count");
                ImGui::TableSetupColumn("Max");
                ImGui::TableSetupColumn("Init");
                ImGui::TableSetupColumn("Waiters");
                ImGui::TableSetupColumn("Attr");
                ImGui::TableSetupColumn("Deleted");
                ImGui::TableHeadersRow();
                for (const EeSemaphoreSnapshot &sema : snapshot.semaphores)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", sema.id);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", sema.count);
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", sema.maxCount);
                    ImGui::TableNextColumn();
                    ImGui::Text("-");
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", sema.waiters);
                    ImGui::TableNextColumn();
                    ImGui::Text("-");
                    ImGui::TableNextColumn();
                    ImGui::Text("0");
                }
                ImGui::EndTable();
            }
        }

        ImGui::SeparatorText("Event flags");
        {
            if (ImGui::BeginTable("evf", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
            {
                ImGui::TableSetupColumn("ID");
                ImGui::TableSetupColumn("Bits");
                ImGui::TableSetupColumn("Init");
                ImGui::TableSetupColumn("Waiters");
                ImGui::TableSetupColumn("Attr");
                ImGui::TableSetupColumn("Deleted");
                ImGui::TableHeadersRow();
                for (const EeEventFlagSnapshot &evf : snapshot.eventFlags)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%d", evf.id);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", evf.bits);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", evf.initBits);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", evf.waiters);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", evf.attr);
                    ImGui::TableNextColumn();
                    ImGui::Text("0");
                }
                ImGui::EndTable();
            }
        }
    }

    void drawIopTab(PS2Runtime &runtime)
    {
        uint8_t *rdram = runtime.memory().getRDRAM();
        const ps2x::iop::DebugSnapshot iopSnapshot = runtime.iopDebugSnapshot();

        struct ModuleRow
        {
            int32_t id = 0;
            std::string path;
            std::string pathKey;
            uint32_t refCount = 0;
            bool loaded = false;
        };

        std::vector<ModuleRow> modules;
        uint32_t moduleLogCount = 0;
        int32_t nextModuleId = 0;
        {
            std::lock_guard<std::mutex> lock(g_sif_module_mutex);
            modules.reserve(g_sif_modules_by_id.size());
            for (const auto &[id, record] : g_sif_modules_by_id)
            {
                ModuleRow row{};
                row.id = id;
                row.path = record.path;
                row.pathKey = record.pathKey;
                row.refCount = record.refCount;
                row.loaded = record.loaded;
                modules.push_back(std::move(row));
            }
            moduleLogCount = g_sif_module_log_count;
            nextModuleId = g_next_sif_module_id;
        }
        std::sort(modules.begin(), modules.end(), [](const ModuleRow &a, const ModuleRow &b)
                  { return a.id < b.id; });

        struct RpcServerRow
        {
            uint32_t sid = 0;
            uint32_t sdPtr = 0;
            bool readable = false;
            t_SifRpcServerData sd{};
        };

        struct RpcClientRow
        {
            uint32_t clientPtr = 0;
            bool busy = false;
            uint32_t lastRpc = 0;
            uint32_t sid = 0;
            bool readable = false;
            t_SifRpcClientData cd{};
        };

        std::vector<RpcServerRow> servers;
        std::vector<RpcClientRow> clients;
        bool rpcInitialized = false;
        uint32_t rpcNextId = 0;
        uint32_t rpcPacketIndex = 0;
        uint32_t rpcServerIndex = 0;
        uint32_t rpcActiveQueue = 0;
        {
            std::lock_guard<std::mutex> lock(g_rpc_mutex);
            rpcInitialized = g_rpc_initialized;
            rpcNextId = g_rpc_next_id;
            rpcPacketIndex = g_rpc_packet_index;
            rpcServerIndex = g_rpc_server_index;
            rpcActiveQueue = g_rpc_active_queue;
            servers.reserve(g_rpc_servers.size());
            for (const auto &[sid, state] : g_rpc_servers)
            {
                RpcServerRow row{};
                row.sid = sid;
                row.sdPtr = state.sd_ptr;
                row.readable = readGuestObjectNoThrow(rdram, state.sd_ptr, row.sd);
                servers.push_back(row);
            }

            clients.reserve(g_rpc_clients.size());
            for (const auto &[clientPtr, state] : g_rpc_clients)
            {
                RpcClientRow row{};
                row.clientPtr = clientPtr;
                row.busy = state.busy;
                row.lastRpc = state.last_rpc;
                row.sid = state.sid;
                row.readable = readGuestObjectNoThrow(rdram, clientPtr, row.cd);
                clients.push_back(row);
            }
        }
        std::sort(servers.begin(), servers.end(), [](const RpcServerRow &a, const RpcServerRow &b)
                  { return a.sid < b.sid; });
        std::sort(clients.begin(), clients.end(), [](const RpcClientRow &a, const RpcClientRow &b)
                  { return a.clientPtr < b.clientPtr; });

        auto hasServer = [&](uint32_t sid)
        {
            return std::any_of(servers.begin(), servers.end(), [sid](const RpcServerRow &row)
                               { return row.sid == sid; });
        };

        ImGui::SeparatorText("IOP / SIF modules");
        ImGui::Text("Tracked modules: %zu loaded=%zu nextId=%d moduleLogs=%u",
                    modules.size(),
                    static_cast<size_t>(std::count_if(modules.begin(), modules.end(), [](const ModuleRow &row)
                                                      { return row.loaded; })),
                    nextModuleId,
                    moduleLogCount);
        ImGui::TextDisabled("This table is fed by SifLoadModule/SifLoadModuleBuffer/SifStopModule tracking.");

        if (ImGui::BeginTable("iop_modules", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, 180)))
        {
            ImGui::TableSetupColumn("ID");
            ImGui::TableSetupColumn("Loaded");
            ImGui::TableSetupColumn("Refs");
            ImGui::TableSetupColumn("Key");
            ImGui::TableSetupColumn("Path");
            ImGui::TableHeadersRow();
            for (const ModuleRow &row : modules)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.id);
                ImGui::TableNextColumn();
                ImGui::Text("%s", row.loaded ? "yes" : "no");
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.refCount);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.pathKey.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.path.c_str());
            }
            ImGui::EndTable();
        }

        ImGui::SeparatorText("ps2xIOP HLE services");
        if (ImGui::BeginTable("iop_hle_services", 5, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn("Service");
            ImGui::TableSetupColumn("Active");
            ImGui::TableSetupColumn("SID");
            ImGui::TableSetupColumn("EE server");
            ImGui::TableSetupColumn("Metrics");
            ImGui::TableHeadersRow();
            for (const ps2x::iop::DebugService &service : iopSnapshot.services)
            {
                if (service.sids.empty())
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(service.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(service.active ? "yes" : "no");
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted("-");
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted("-");
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", service.metrics.size());
                    continue;
                }

                for (const uint32_t sid : service.sids)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(service.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(service.active ? "yes" : "no");
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", sid);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(hasServer(sid) ? "yes" : "no");
                    ImGui::TableNextColumn();
                    if (service.metrics.empty())
                    {
                        ImGui::TextUnformatted("-");
                    }
                    else
                    {
                        std::string metrics;
                        for (const ps2x::iop::DebugMetric &metric : service.metrics)
                        {
                            if (!metrics.empty())
                            {
                                metrics += ", ";
                            }
                            std::ostringstream value;
                            value << metric.name << "=";
                            if (metric.hexadecimal)
                            {
                                value << "0x" << std::hex << metric.value;
                            }
                            else
                            {
                                value << std::dec << metric.value;
                            }
                            metrics += value.str();
                        }
                        ImGui::TextUnformatted(metrics.c_str());
                    }
                }
            }
            ImGui::EndTable();
        }

        for (const std::string &diagnostic : iopSnapshot.diagnostics)
        {
            ImGui::TextDisabled("%s", diagnostic.c_str());
        }

        ImGui::SeparatorText("SIF RPC state");
        ImGui::Text("initialized=%u servers=%zu clients=%zu nextId=%u packetIndex=%u serverIndex=%u activeQueue=0x%08X",
                    rpcInitialized ? 1u : 0u,
                    servers.size(),
                    clients.size(),
                    rpcNextId,
                    rpcPacketIndex,
                    rpcServerIndex,
                    rpcActiveQueue);

        if (ImGui::BeginTable("rpc_servers", 10, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, 180)))
        {
            ImGui::TableSetupColumn("SID");
            ImGui::TableSetupColumn("Name");
            ImGui::TableSetupColumn("sd*");
            ImGui::TableSetupColumn("func");
            ImGui::TableSetupColumn("buf");
            ImGui::TableSetupColumn("size");
            ImGui::TableSetupColumn("cfunc");
            ImGui::TableSetupColumn("queue");
            ImGui::TableSetupColumn("recv");
            ImGui::TableSetupColumn("rpc#");
            ImGui::TableHeadersRow();
            for (const RpcServerRow &row : servers)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.sid);
                ImGui::TableNextColumn();
                const std::string serviceName = iopRpcSidName(iopSnapshot, row.sid);
                ImGui::TextUnformatted(serviceName.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.sdPtr);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.sd.func : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.sd.buf : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.readable ? row.sd.size : 0);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.sd.cfunc : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.sd.base : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X/%d", row.readable ? row.sd.recvbuf : 0u, row.readable ? row.sd.rsize : 0);
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.readable ? row.sd.rpc_number : 0);
            }
            ImGui::EndTable();
        }

        if (ImGui::BeginTable("rpc_clients", 9, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, 160)))
        {
            ImGui::TableSetupColumn("client*");
            ImGui::TableSetupColumn("SID");
            ImGui::TableSetupColumn("Name");
            ImGui::TableSetupColumn("Busy");
            ImGui::TableSetupColumn("LastRpc");
            ImGui::TableSetupColumn("cmd");
            ImGui::TableSetupColumn("buf");
            ImGui::TableSetupColumn("cbuf");
            ImGui::TableSetupColumn("server*");
            ImGui::TableHeadersRow();
            for (const RpcClientRow &row : clients)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.clientPtr);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.sid);
                ImGui::TableNextColumn();
                const std::string serviceName = iopRpcSidName(iopSnapshot, row.sid);
                ImGui::TextUnformatted(serviceName.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.busy ? 1u : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.lastRpc);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.cd.command : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.cd.buf : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.cd.cbuf : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.readable ? row.cd.server : 0u);
            }
            ImGui::EndTable();
        }
    }

    void drawRpcHistoryTab(PS2Runtime &runtime)
    {
        const ps2x::iop::DebugSnapshot iopSnapshot = runtime.iopDebugSnapshot();
        std::vector<SifRpcDebugEvent> events;
        uint64_t nextSeq = 0;
        {
            std::lock_guard<std::mutex> lock(g_rpc_mutex);
            nextSeq = g_sif_rpc_debug_next_seq;
            events.reserve(kSifRpcDebugHistoryCount);
            for (size_t i = 0; i < kSifRpcDebugHistoryCount; ++i)
            {
                const SifRpcDebugEvent &event = g_sif_rpc_debug_history[i];
                if (event.seq != 0u)
                {
                    events.push_back(event);
                }
            }
        }
        std::sort(events.begin(), events.end(), [](const SifRpcDebugEvent &a, const SifRpcDebugEvent &b)
                  { return a.seq > b.seq; });

        ImGui::Text("RPC events: %zu captured, nextSeq=%llu", events.size(), static_cast<unsigned long long>(nextSeq));
        ImGui::TextDisabled("Ring buffer fed by SifInitRpc/SifBindRpc/SifRegisterRpc/SifCallRpc.");

        static bool onlyCalls = false;
        static bool hideBindNoise = false;
        ImGui::Checkbox("Only CallRpc", &onlyCalls);
        ImGui::SameLine();
        ImGui::Checkbox("Hide bind/register/init", &hideBindNoise);

        ImGui::SeparatorText("IOP/RPC tracer");
        ImGui::TextDisabled("Unhandled rows are RPC calls that no HLE service or EE server callback consumed; the runtime used copy/zero fallback.");
        static bool tracerOnlyUnhandled = true;
        ImGui::Checkbox("Only unhandled", &tracerOnlyUnhandled);
        if (ImGui::BeginTable("iop_rpc_tracer", 9,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                              ImVec2(0, 220)))
        {
            ImGui::TableSetupColumn("Seq");
            ImGui::TableSetupColumn("SID");
            ImGui::TableSetupColumn("Name");
            ImGui::TableSetupColumn("Rpc#");
            ImGui::TableSetupColumn("PC");
            ImGui::TableSetupColumn("Send");
            ImGui::TableSetupColumn("Recv");
            ImGui::TableSetupColumn("Send[0..15]");
            ImGui::TableSetupColumn("Recv[0..15]");
            ImGui::TableHeadersRow();

            for (const SifRpcDebugEvent &event : events)
            {
                const char *op = event.op ? event.op : "";
                if (std::strcmp(op, "CallRpc") != 0)
                {
                    continue;
                }
                const bool unhandled = (event.flags & kSifRpcDebugFlagUnhandled) != 0u;
                if (tracerOnlyUnhandled && !unhandled)
                {
                    continue;
                }

                const std::string sendPreview = rpcPreviewBytes(event.sendPreview, event.sendPreviewSize);
                const std::string recvPreview = rpcPreviewBytes(event.recvPreview, event.recvPreviewSize);

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(event.seq));
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.sid);
                ImGui::TableNextColumn();
                const std::string serviceName = iopRpcSidName(iopSnapshot, event.sid);
                ImGui::TextUnformatted(serviceName.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.rpcNum);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.pc);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X/%u", event.sendBuf, event.sendSize);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X/%u", event.recvBuf, event.recvSize);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(sendPreview.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(recvPreview.c_str());
            }
            ImGui::EndTable();
        }

        if (ImGui::BeginTable("rpc_history", 20,
                              ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable |
                                  ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                              ImVec2(0, 360)))
        {
            ImGui::TableSetupColumn("Seq");
            ImGui::TableSetupColumn("Op");
            ImGui::TableSetupColumn("TID");
            ImGui::TableSetupColumn("PC");
            ImGui::TableSetupColumn("RA");
            ImGui::TableSetupColumn("SID");
            ImGui::TableSetupColumn("Name");
            ImGui::TableSetupColumn("Rpc#");
            ImGui::TableSetupColumn("Client");
            ImGui::TableSetupColumn("Server");
            ImGui::TableSetupColumn("Send");
            ImGui::TableSetupColumn("SSize");
            ImGui::TableSetupColumn("Recv");
            ImGui::TableSetupColumn("RSize");
            ImGui::TableSetupColumn("ResultPtr");
            ImGui::TableSetupColumn("Mode");
            ImGui::TableSetupColumn("EndFunc");
            ImGui::TableSetupColumn("EndParam");
            ImGui::TableSetupColumn("Sema");
            ImGui::TableSetupColumn("Flags");
            ImGui::TableHeadersRow();

            for (const SifRpcDebugEvent &event : events)
            {
                const char *op = event.op ? event.op : "";
                if (onlyCalls && std::strcmp(op, "CallRpc") != 0)
                {
                    continue;
                }
                if (hideBindNoise && std::strcmp(op, "CallRpc") != 0)
                {
                    continue;
                }

                const std::string flags = rpcDebugFlags(event.flags);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(event.seq));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(op);
                ImGui::TableNextColumn();
                ImGui::Text("%u", event.threadId);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.pc);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.ra);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.sid);
                ImGui::TableNextColumn();
                const std::string serviceName = iopRpcSidName(iopSnapshot, event.sid);
                ImGui::TextUnformatted(serviceName.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.rpcNum);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.clientPtr);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.serverPtr);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.sendBuf);
                ImGui::TableNextColumn();
                ImGui::Text("%u", event.sendSize);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.recvBuf);
                ImGui::TableNextColumn();
                ImGui::Text("%u", event.recvSize);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.resultPtr);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.mode);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.endFunc);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.endParam);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", event.semaId);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(flags.c_str());
            }
            ImGui::EndTable();
        }
    }

    void drawPadBytes(const uint8_t *data, size_t size)
    {
        char bytes[3 * 32 + 1]{};
        const size_t count = std::min<size_t>(size, 32u);
        for (size_t i = 0; i < count; ++i)
        {
            std::snprintf(bytes + (i * 3), sizeof(bytes) - (i * 3), "%02X ", data[i]);
        }
        ImGui::TextUnformatted(bytes);
    }

    void drawPadTab()
    {
        const ps2_stubs::PadDebugSnapshot snapshot = ps2_stubs::getPadDebugSnapshot();

        ImGui::SeparatorText("PAD global state");
        ImGui::Text("override=%u readLogCount=%d", snapshot.overrideEnabled ? 1u : 0u, snapshot.readLogCount);
        ImGui::SameLine();
        ImGui::Text("override buttons=0x%04X lx=%u ly=%u rx=%u ry=%u",
                    snapshot.overrideButtons,
                    snapshot.overrideLx,
                    snapshot.overrideLy,
                    snapshot.overrideRx,
                    snapshot.overrideRy);
        ImGui::Text("override pressed: %s", pressedPadButtons(snapshot.overrideButtons).c_str());

        if (ImGui::BeginTable("pad_ports", 15, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn("Port");
            ImGui::TableSetupColumn("Slot");
            ImGui::TableSetupColumn("Open");
            ImGui::TableSetupColumn("Mode");
            ImGui::TableSetupColumn("Pressure");
            ImGui::TableSetupColumn("Req");
            ImGui::TableSetupColumn("DMA");
            ImGui::TableSetupColumn("Read#");
            ImGui::TableSetupColumn("ReadAddr");
            ImGui::TableSetupColumn("Source");
            ImGui::TableSetupColumn("Buttons raw");
            ImGui::TableSetupColumn("Pressed");
            ImGui::TableSetupColumn("LX/LY");
            ImGui::TableSetupColumn("RX/RY");
            ImGui::TableSetupColumn("Mask");
            ImGui::TableHeadersRow();

            for (size_t port = 0; port < ps2_stubs::kPadDebugPortCount; ++port)
            {
                for (size_t slot = 0; slot < ps2_stubs::kPadDebugSlotCount; ++slot)
                {
                    const ps2_stubs::PadDebugPortSnapshot &row = snapshot.ports[port][slot];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", port);
                    ImGui::TableNextColumn();
                    ImGui::Text("%zu", slot);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.open ? 1u : 0u);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.analogMode ? "analog" : "digital");
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.pressureEnabled ? 1u : 0u);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", row.reqState);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", row.dmaAddr);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u", row.readCount);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%08X", row.lastReadDataAddr);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(row.lastUsedOverride ? "override" : (row.lastUsedBackend ? "backend" : "fallback"));
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%04X", row.lastButtons);
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(pressedPadButtons(row.lastButtons).c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%u/%u", row.lx, row.ly);
                    ImGui::TableNextColumn();
                    ImGui::Text("%u/%u", row.rx, row.ry);
                    ImGui::TableNextColumn();
                    ImGui::Text("0x%04X", row.buttonMask);
                }
            }
            ImGui::EndTable();
        }

        ImGui::SeparatorText("Last scePadRead bytes");
        for (size_t port = 0; port < ps2_stubs::kPadDebugPortCount; ++port)
        {
            for (size_t slot = 0; slot < ps2_stubs::kPadDebugSlotCount; ++slot)
            {
                const ps2_stubs::PadDebugPortSnapshot &row = snapshot.ports[port][slot];
                ImGui::Text("port=%zu slot=%zu ok=%u data:", port, slot, row.lastReadOk ? 1u : 0u);
                ImGui::SameLine();
                drawPadBytes(row.lastData, ps2_stubs::kPadDebugDataSize);
            }
        }

        ImGui::SeparatorText("PS2 active-low button layout");
        ImGui::TextUnformatted("byte[2:3] raw is active-low: 0 means pressed, 1 means released.");
        ImGui::TextUnformatted("bits: Select,L3,R3,Start,Up,Right,Down,Left,L2,R2,L1,R1,Triangle,Circle,Cross,Square");
    }

    void drawGsReplayControlsBlock(const ps2x::gs_dump::ReplaySnapshot &snap, bool compact)
    {
        if (!snap.active)
            return;

        ImGui::SeparatorText(uiT("Pemutar Rekaman GS (.gs)", "GS Dump Replayer (.gs)"));
        ImGui::Text(uiT("Frame: %u / %u | Paket: %u / %u | Dirender: %llu",
                        "Frame: %u / %u | Packets: %u / %u | Rendered: %llu"),
                    snap.currentFrame + 1u,
                    std::max(1u, snap.totalFrames),
                    snap.currentPacket,
                    snap.totalPackets,
                    static_cast<unsigned long long>(snap.totalRenderedFrames));
        if (!compact && (!snap.serial.empty() || snap.crc != 0u || !snap.filePath.empty()))
        {
            ImGui::TextWrapped("Serial: %s | CRC: 0x%08X | File: %s",
                               snap.serial.empty() ? "-" : snap.serial.c_str(),
                               snap.crc,
                               snap.filePath.c_str());
        }

        if (ImGui::Button(snap.paused ? uiT("Lanjut (Space)###gs_play", "Resume (Space)###gs_play")
                                      : uiT("Jeda (Space)###gs_play", "Pause (Space)###gs_play")))
        {
            ps2x::gs_dump::setReplayPaused(!snap.paused);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Langkah Frame (Right/N)###gs_step", "Step Frame (Right/N)###gs_step")))
        {
            ps2x::gs_dump::setReplayPaused(true);
            ps2x::gs_dump::requestReplayStep(1u);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Ulang (R)###gs_rst", "Restart (R)###gs_rst")))
        {
            ps2x::gs_dump::requestReplayRestart();
        }
        ImGui::SameLine();
        bool loopVal = snap.loop;
        if (ImGui::Checkbox(uiT("Ulang Terus###gs_loop", "Loop###gs_loop"), &loopVal))
        {
            ps2x::gs_dump::setReplayLoop(loopVal);
        }
        if (snap.paused)
        {
            ImGui::SameLine();
            if (ImGui::Button(uiT("Render Ulang###gs_rerend", "Re-render###gs_rerend")))
            {
                ps2x::gs_dump::requestReplayRerender();
            }
        }
    }

    void drawGsTab(PS2Runtime &runtime)
    {
        GSRegisters &regs = runtime.memory().gs();
        const GSDebugSnapshot gs = runtime.gs().getDebugSnapshot();

        ImGui::SeparatorText("GS private registers");
        if (ImGui::BeginTable("gspriv", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        {
            auto row64 = [](const char *name, uint64_t value)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(name);
                ImGui::TableNextColumn();
                ImGui::Text("0x%016llX", static_cast<unsigned long long>(value));
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(value));
                ImGui::TableNextColumn();
                ImGui::Text("lo=0x%08X hi=0x%08X", static_cast<uint32_t>(value), static_cast<uint32_t>(value >> 32));
            };
            ImGui::TableSetupColumn("Reg");
            ImGui::TableSetupColumn("Hex64");
            ImGui::TableSetupColumn("Dec");
            ImGui::TableSetupColumn("Split");
            ImGui::TableHeadersRow();
            row64("PMODE", regs.pmode);
            row64("SMODE2", regs.smode2);
            row64("DISPFB1", regs.dispfb1);
            row64("DISPLAY1", regs.display1);
            row64("DISPFB2", regs.dispfb2);
            row64("DISPLAY2", regs.display2);
            row64("BGCOLOR", regs.bgcolor);
            row64("CSR", regs.csr.load());
            row64("IMR", regs.imr);
            row64("BUSDIR", regs.busdir);
            row64("SIGLBLID", regs.siglblid);
            ImGui::EndTable();
        }

        ImGui::SeparatorText("GS draw state");
        ImGui::Text("PRIM type=%s iip=%u tme=%u fge=%u abe=%u aa1=%u fst=%u ctxt=%u fix=%u",
                    primTypeName(gs.prim.type), gs.prim.iip, gs.prim.tme, gs.prim.fge, gs.prim.abe,
                    gs.prim.aa1, gs.prim.fst, gs.prim.ctxt, gs.prim.fix);
        ImGui::Text("TEXA ta0=0x%02X aem=%u ta1=0x%02X | TEXCLUT cbw=%u cou=%u cov=%u",
                    gs.texa.ta0, gs.texa.aem ? 1u : 0u, gs.texa.ta1, gs.texclut.cbw, gs.texclut.cou, gs.texclut.cov);
        ImGui::Text("BITBLT sbp=%u sbw=%u spsm=0x%02X dbp=%u dbw=%u dpsm=0x%02X",
                    gs.bitbltbuf.sbp, gs.bitbltbuf.sbw, gs.bitbltbuf.spsm, gs.bitbltbuf.dbp, gs.bitbltbuf.dbw, gs.bitbltbuf.dpsm);
        ImGui::Text("TRXPOS ss=(%u,%u) ds=(%u,%u) dir=%u | TRXREG %ux%u TRXDIR=%u copied=%u/%u at=(%u,%u)",
                    gs.trxpos.ssax, gs.trxpos.ssay, gs.trxpos.dsax, gs.trxpos.dsay, gs.trxpos.dir,
                    gs.trxreg.rrw, gs.trxreg.rrh, gs.trxdir, gs.transferCopiedPixels, gs.transferTotalPixels,
                    gs.transferX, gs.transferY);
        ImGui::Text("Host presentation: has=%u size=%ux%u displayFbp=%u sourceFbp=%u preferred=%u lastDisplayBaseBytes=0x%08X localToHostPending=%zu",
                    gs.hasHostPresentationFrame ? 1u : 0u,
                    gs.hostPresentationWidth,
                    gs.hostPresentationHeight,
                    gs.hostPresentationDisplayFbp,
                    gs.hostPresentationSourceFbp,
                    gs.hostPresentationUsedPreferred ? 1u : 0u,
                    gs.lastDisplayBaseBytes,
                    gs.localToHostPendingBytes);
        ImGui::Text("Preferred source: has=%u frame fbp=%u fbw=%u psm=0x%02X destFbp=%u",
                    gs.hasPreferredDisplaySource ? 1u : 0u,
                    gs.preferredDisplaySourceFrame.fbp,
                    gs.preferredDisplaySourceFrame.fbw,
                    gs.preferredDisplaySourceFrame.psm,
                    gs.preferredDisplayDestFbp);

        drawGsContext("Context 0", gs.ctx[0]);
        drawGsContext("Context 1", gs.ctx[1]);

        const ps2x::gs_dump::ReplaySnapshot replaySnap = ps2x::gs_dump::getReplaySnapshot();
        if (replaySnap.active)
        {
            drawGsReplayControlsBlock(replaySnap, false);
        }
        else
        {
            ImGui::SeparatorText("GS Dump (.gs PCSX2)");
            static int s_dumpFrames = 3;
            static char s_dumpPathBuf[256] = {};
            if (s_dumpPathBuf[0] == '\0')
            {
                const std::string defPath = (basara::recomp_launcher::dataLogDir() / "basara2_capture.gs").generic_string();
                std::snprintf(s_dumpPathBuf, sizeof(s_dumpPathBuf), "%s", defPath.c_str());
            }
            const ps2x::gs_dump::CaptureStatus cap = ps2x::gs_dump::getCaptureStatus();
            ImGui::SetNextItemWidth(110.0f);
            ImGui::InputInt("Capture Frames", &s_dumpFrames);
            s_dumpFrames = std::clamp(s_dumpFrames, 1, 120);
            ImGui::SameLine();
            if (!cap.active && !cap.pending)
            {
                if (ImGui::Button("Record .gs Dump"))
                {
                    ps2x::gs_dump::requestCapture(std::filesystem::path(s_dumpPathBuf), s_dumpFrames, 0u);
                }
                ImGui::SameLine();
                if (ImGui::Button("Record 3 Frames"))
                {
                    const uint64_t vt = regs.vsyncTick.load(std::memory_order_acquire);
                    const std::filesystem::path autoPath = basara::recomp_launcher::dataLogDir() / ("gs_capture_" + std::to_string(vt) + ".gs");
                    ps2x::gs_dump::requestCapture(autoPath, 3, 0u);
                }
            }
            else
            {
                if (ImGui::Button("Stop Capture"))
                {
                    ps2x::gs_dump::stopCapture();
                }
                ImGui::SameLine();
                ImGui::Text("%s (%d frames left, %llu pkts)",
                            cap.active ? "Recording" : "Armed (next VSync)",
                            cap.framesRemaining,
                            static_cast<unsigned long long>(cap.packetsWritten));
            }
            ImGui::InputText("Output .gs path", s_dumpPathBuf, sizeof(s_dumpPathBuf));
            if (!cap.lastSavedPath.empty())
            {
                ImGui::TextWrapped("Last saved .gs: %s (%llu pkts, %llu bytes)",
                                   cap.lastSavedPath.c_str(),
                                   static_cast<unsigned long long>(cap.packetsWritten),
                                   static_cast<unsigned long long>(cap.bytesWritten));
            }
            if (!cap.lastError.empty())
            {
                ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "%s", cap.lastError.c_str());
            }
        }

        ImGui::SeparatorText("Black Box Bug Catcher (F9 / Auto)");
        const ps2x::bug_catcher::BugCatcherStatus bcSt = ps2x::bug_catcher::getStatus();
        const ps2x::bug_catcher::GsHwTelemetrySnapshot gsTel = ps2x::bug_catcher::getGsHwTelemetry();
        if (ImGui::Button("Capture Bug Bundle (F9)"))
        {
            ps2x::bug_catcher::requestManualCapture();
        }
        ImGui::SameLine();
        ImGui::Text("Manual: %u | Auto: %u/%u (%s)",
                    bcSt.manualCount,
                    bcSt.autoCount,
                    bcSt.autoLimit,
                    bcSt.autoEnabled ? "Auto ON" : "Auto OFF");
        ImGui::TextDisabled("GS counters: skippedPrim=%llu skippedPsm=%llu unsupBlend=%llu ringStalls=%llu oversized=%llu shaderErr=%llu",
                            static_cast<unsigned long long>(gsTel.skippedPrim),
                            static_cast<unsigned long long>(gsTel.skippedPsm),
                            static_cast<unsigned long long>(gsTel.unsupportedBlend),
                            static_cast<unsigned long long>(gsTel.ringStalls),
                            static_cast<unsigned long long>(gsTel.oversizedBatches),
                            static_cast<unsigned long long>(gsTel.shaderErrors));
        if (!bcSt.lastBundlePath.empty())
        {
            ImGui::TextWrapped("Last bug bundle (%s): %s", bcSt.lastReason.c_str(), bcSt.lastBundlePath.c_str());
        }

        ImGui::SeparatorText("GS history");
        bool gsHistoryPaused = runtime.gs().isDebugHistoryPaused();
        std::vector<GSDebugHistoryEntry> history = runtime.gs().getDebugHistory();
        uint32_t latestFrame = 0u;
        if (!history.empty())
        {
            latestFrame = history.back().frameIndex;
        }

        static bool s_gsHistoryCurrentFrameOnly = false;
        static bool s_gsHistoryDrawsOnly = false;
        static std::string s_lastGsDumpPath;
        static std::string s_lastGsDumpError;

        ImGui::Text("Ring entries: %zu / 512%s", history.size(), gsHistoryPaused ? " (paused)" : "");
        ImGui::SameLine();
        if (ImGui::Button("Clear GS history"))
        {
            runtime.gs().clearDebugHistory();
            history.clear();
            latestFrame = 0u;
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Pause capture", &gsHistoryPaused))
        {
            runtime.gs().setDebugHistoryPaused(gsHistoryPaused);
        }
        ImGui::SameLine();
        if (ImGui::Button("Dump GS TXT"))
        {
            s_lastGsDumpError.clear();
            const std::filesystem::path dumpPath = makeDebugDumpPath("gs_history", latestFrame);
            if (writeGsDebugDump(dumpPath, regs, gs, history, s_gsHistoryCurrentFrameOnly, s_gsHistoryDrawsOnly, latestFrame, s_lastGsDumpError))
            {
                s_lastGsDumpPath = dumpPath.string();
                ImGui::SetClipboardText(s_lastGsDumpPath.c_str());
            }
            else
            {
                s_lastGsDumpPath.clear();
            }
        }
        if (gsHistoryPaused)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("history capture stopped");
        }

        ImGui::Checkbox("Current frame only", &s_gsHistoryCurrentFrameOnly);
        ImGui::SameLine();
        ImGui::Checkbox("Draws only", &s_gsHistoryDrawsOnly);
        if (!s_lastGsDumpPath.empty())
        {
            ImGui::TextDisabled("Last dump copied to clipboard: %s", s_lastGsDumpPath.c_str());
        }
        if (!s_lastGsDumpError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Dump failed: %s", s_lastGsDumpError.c_str());
        }

        if (ImGui::BeginTable("gs_history", 16, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX, ImVec2(0, 260)))
        {
            ImGui::TableSetupColumn("Seq");
            ImGui::TableSetupColumn("Frame");
            ImGui::TableSetupColumn("Tick");
            ImGui::TableSetupColumn("Kind");
            ImGui::TableSetupColumn("Prim");
            ImGui::TableSetupColumn("Ctx");
            ImGui::TableSetupColumn("FBP/PSM");
            ImGui::TableSetupColumn("ZBP/PSM");
            ImGui::TableSetupColumn("TEST");
            ImGui::TableSetupColumn("ALPHA");
            ImGui::TableSetupColumn("TEX0");
            ImGui::TableSetupColumn("XY");
            ImGui::TableSetupColumn("Z");
            ImGui::TableSetupColumn("A");
            ImGui::TableSetupColumn("GIF/REG/XFER");
            ImGui::TableSetupColumn("Present");
            ImGui::TableHeadersRow();

            for (auto it = history.rbegin(); it != history.rend(); ++it)
            {
                const GSDebugHistoryEntry &row = *it;
                if (s_gsHistoryCurrentFrameOnly && row.frameIndex != latestFrame)
                {
                    continue;
                }
                if (s_gsHistoryDrawsOnly && row.kind != GSDebugEventKind::Draw)
                {
                    continue;
                }

                const uint64_t test = row.test;
                const uint64_t alpha = row.alpha;
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(row.seq));
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.frameIndex);
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(row.vsyncTick));
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(gsDebugEventKindName(row.kind));
                ImGui::TableNextColumn();
                ImGui::Text("%s", primTypeName(row.prim.type));
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.prim.ctxt ? 1u : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("%u/%u/0x%02X", row.frame.fbp, row.frame.fbw, row.frame.psm);
                ImGui::TableNextColumn();
                ImGui::Text("%u/0x%02X m=%u", row.zbuf.zbp, row.zbuf.psm, row.zbuf.zmask ? 1u : 0u);
                ImGui::TableNextColumn();
                ImGui::Text("ATE=%llu ATST=%llu AREF=%02llX AFAIL=%llu ZTE=%llu ZTST=%llu",
                            (test >> 0) & 1ull,
                            (test >> 1) & 7ull,
                            (test >> 4) & 0xffull,
                            (test >> 12) & 3ull,
                            (test >> 16) & 1ull,
                            (test >> 17) & 3ull);
                ImGui::TableNextColumn();
                ImGui::Text("0x%016llX", static_cast<unsigned long long>(alpha));
                ImGui::TableNextColumn();
                ImGui::Text("tbp=%u psm=0x%02X %ux%u cbp=%u cpsm=0x%02X",
                            row.tex0.tbp0,
                            row.tex0.psm,
                            1u << row.tex0.tw,
                            1u << row.tex0.th,
                            row.tex0.cbp,
                            row.tex0.cpsm);
                ImGui::TableNextColumn();
                if (row.kind == GSDebugEventKind::Draw)
                    ImGui::Text("%.1f..%.1f / %.1f..%.1f", row.xMin, row.xMax, row.yMin, row.yMax);
                else
                    ImGui::TextUnformatted("-");
                ImGui::TableNextColumn();
                if (row.kind == GSDebugEventKind::Draw)
                    ImGui::Text("%.0f..%.0f", row.zMin, row.zMax);
                else
                    ImGui::TextUnformatted("-");
                ImGui::TableNextColumn();
                if (row.kind == GSDebugEventKind::Draw)
                    ImGui::Text("%u..%u", row.aMin, row.aMax);
                else
                    ImGui::TextUnformatted("-");
                ImGui::TableNextColumn();
                if (row.kind == GSDebugEventKind::GifTag)
                {
                    ImGui::Text("%s nloop=%u nreg=%u size=%u", gifFormatName(row.gifFlg), row.gifNloop, row.gifNreg, row.gifSizeBytes);
                }
                else if (row.kind == GSDebugEventKind::Register)
                {
                    ImGui::Text("%s(0x%02X)=0x%016llX", gsRegName(row.reg), row.reg, static_cast<unsigned long long>(row.regValue));
                }
                else if (row.kind == GSDebugEventKind::Transfer)
                {
                    ImGui::Text("TRXDIR=%u %ux%u pix=%u sbp=%u dbp=%u", row.trxdir, row.trxreg.rrw, row.trxreg.rrh, row.transferPixels, row.bitbltbuf.sbp, row.bitbltbuf.dbp);
                }
                else
                {
                    ImGui::TextUnformatted("-");
                }
                ImGui::TableNextColumn();
                if (row.kind == GSDebugEventKind::Present)
                {
                    ImGui::Text("%ux%u display=%u source=%u pref=%u", row.width, row.height, row.displayFbp, row.sourceFbp, row.usedPreferred ? 1u : 0u);
                }
                else
                {
                    ImGui::TextUnformatted("-");
                }
            }
            ImGui::EndTable();
        }
    }

    void drawFileCdTab(PS2Runtime &runtime)
    {
        (void)runtime;

        const PS2Runtime::IoPaths &ioPaths = PS2Runtime::getIoPaths();
        ImGui::SeparatorText("Runtime IO paths");
        textPath("ELF", ioPaths.elfPath);
        textPath("ELF dir", ioPaths.elfDirectory);
        textPath("Host root", ioPaths.hostRoot);
        textPath("CD root", ioPaths.cdRoot);
        textPath("CD image", ioPaths.cdImage);
        textPath("MC root", ioPaths.mcRoot);

        bool pathsInitialized = false;
        std::filesystem::path hostBase;
        std::filesystem::path cdromBase;
        std::filesystem::path hostCwd;
        std::filesystem::path cdromCwd;
        std::string cwdDevice;
        {
            std::lock_guard<std::mutex> lock(g_ps2_path_mutex);
            pathsInitialized = g_ps2_paths_initialized;
            hostBase = g_host_base;
            cdromBase = g_cdrom_base;
            hostCwd = g_host_cwd;
            cdromCwd = g_cdrom_cwd;
            cwdDevice = g_ps2_cwd_device;
        }

        ImGui::SeparatorText("PS2 path resolver");
        ImGui::Text("initialized=%u cwdDevice=%s", pathsInitialized ? 1u : 0u, cwdDevice.c_str());
        textPath("host base", hostBase);
        textPath("cdrom base", cdromBase);
        textPath("host cwd", hostCwd);
        textPath("cdrom cwd", cdromCwd);

        struct FdRow
        {
            int fd = 0;
            std::string device;
            std::string path;
        };

        std::vector<FdRow> fds;
        for (const PS2VfsDescriptorInfo &descriptor : runtime.vfs().descriptors())
        {
            fds.push_back({descriptor.descriptor, descriptor.device, descriptor.path});
        }
        std::sort(fds.begin(), fds.end(), [](const FdRow &a, const FdRow &b)
                  { return a.fd < b.fd; });

        ImGui::SeparatorText("FileIO descriptors");
        ImGui::Text("Open VFS descriptors: %zu", fds.size());
        if (ImGui::BeginTable("fileio_fds", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable, ImVec2(0, 90)))
        {
            ImGui::TableSetupColumn("FD");
            ImGui::TableSetupColumn("Device");
            ImGui::TableSetupColumn("Path");
            ImGui::TableHeadersRow();
            for (const FdRow &row : fds)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.fd);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.device.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.path.c_str());
            }
            ImGui::EndTable();
        }

        const ps2_stubs::CdDebugSnapshot cd = ps2_stubs::getCdDebugSnapshot();
        ImGui::SeparatorText("CDVD / sceCd state");
        ImGui::Text("initialized=%u lastError=%d mode=0x%08X streamingLbn=0x%08X endLbn=0x%08X nextPseudoLbn=0x%08X",
                    cd.initialized ? 1u : 0u,
                    cd.lastError,
                    cd.mode,
                    cd.streamingLbn,
                    cd.streamingEndLbn,
                    cd.nextPseudoLbn);
        ImGui::Text("imageValid=%u imageSize=%llu leafIndexBuilt=%u leafIndex=%zu looseIndex=%zu registeredFiles=%zu",
                    cd.imageSizeValid ? 1u : 0u,
                    static_cast<unsigned long long>(cd.imageSizeBytes),
                    cd.leafIndexBuilt ? 1u : 0u,
                    cd.leafIndexCount,
                    cd.loosePathIndexCount,
                    cd.files.size());
        textPath("CD resolved root", cd.cdRoot);
        textPath("CD image path", cd.cdImage);
        textPath("CD image size path", cd.imageSizePath);
        textPath("CD leaf index root", cd.leafIndexRoot);

        if (ImGui::BeginTable("cd_files", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, 180)))
        {
            ImGui::TableSetupColumn("Key");
            ImGui::TableSetupColumn("Base LBN");
            ImGui::TableSetupColumn("End LBN");
            ImGui::TableSetupColumn("Sectors");
            ImGui::TableSetupColumn("Bytes");
            ImGui::TableSetupColumn("Host path");
            ImGui::TableHeadersRow();
            for (const ps2_stubs::CdDebugFileEntry &row : cd.files)
            {
                const uint32_t endLbn = row.baseLbn + row.sectors;
                const std::string hostPath = pathToString(row.hostPath);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.key.c_str());
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.baseLbn);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", endLbn);
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.sectors);
                ImGui::TableNextColumn();
                ImGui::Text("%u", row.sizeBytes);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(hostPath.c_str());
            }
            ImGui::EndTable();
        }

        const ps2_stubs::MemoryCardDebugSnapshot mc = ps2_stubs::getMemoryCardDebugSnapshot();
        ImGui::SeparatorText("Memory card state");
        ImGui::Text("lastCmd=0x%X lastResult=%d nextFd=%d cvCursor=%d openFiles=%zu",
                    mc.lastCmd,
                    mc.lastResult,
                    mc.nextFd,
                    mc.cvFileCursor,
                    mc.openFiles.size());

        if (ImGui::BeginTable("mc_ports", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn("Port");
            ImGui::TableSetupColumn("Formatted");
            ImGui::TableSetupColumn("Current dir");
            ImGui::TableSetupColumn("Host root");
            ImGui::TableHeadersRow();
            for (const ps2_stubs::MemoryCardDebugPort &port : mc.ports)
            {
                const std::string root = pathToString(port.rootPath);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%d", port.port);
                ImGui::TableNextColumn();
                ImGui::Text("%u", port.formatted ? 1u : 0u);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(port.currentDir.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(root.c_str());
            }
            ImGui::EndTable();
        }

        if (ImGui::BeginTable("mc_open_files", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY, ImVec2(0, 120)))
        {
            ImGui::TableSetupColumn("FD");
            ImGui::TableSetupColumn("Port");
            ImGui::TableSetupColumn("Host path");
            ImGui::TableHeadersRow();
            for (const ps2_stubs::MemoryCardDebugOpenFile &row : mc.openFiles)
            {
                const std::string path = pathToString(row.hostPath);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.fd);
                ImGui::TableNextColumn();
                ImGui::Text("%d", row.port);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(path.c_str());
            }
            ImGui::EndTable();
        }
    }

    void drawIoTab(PS2Runtime &runtime)
    {
        PS2Memory &mem = runtime.memory();
        ImGui::SeparatorText("DMA/VIF/GIF IO registers");
        struct RegRow
        {
            const char *name;
            uint32_t addr;
        };
        static constexpr RegRow rows[] = {
            {"D_STAT", 0x1000e010u},
            {"VIF0_STAT", 0x10003800u},
            {"VIF0_FBRST", 0x10003810u},
            {"VIF0_ERR", 0x10003830u},
            {"VIF1_STAT", 0x10003c00u},
            {"VIF1_FBRST", 0x10003c10u},
            {"VIF1_ERR", 0x10003c30u},
            {"VIF0_CHCR", 0x10008000u},
            {"VIF0_MADR", 0x10008010u},
            {"VIF0_QWC", 0x10008020u},
            {"VIF0_TADR", 0x10008030u},
            {"VIF1_CHCR", 0x10009000u},
            {"VIF1_MADR", 0x10009010u},
            {"VIF1_QWC", 0x10009020u},
            {"VIF1_TADR", 0x10009030u},
            {"GIF_CHCR", 0x1000a000u},
            {"GIF_MADR", 0x1000a010u},
            {"GIF_QWC", 0x1000a020u},
            {"GIF_TADR", 0x1000a030u},
            {"IPU_FROM_CHCR", 0x1000b000u},
            {"IPU_TO_CHCR", 0x1000b400u},
        };

        if (ImGui::BeginTable("ioregs", 3, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable))
        {
            ImGui::TableSetupColumn("Name");
            ImGui::TableSetupColumn("Addr");
            ImGui::TableSetupColumn("Value");
            ImGui::TableHeadersRow();
            for (const auto &row : rows)
            {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.name);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", row.addr);
                ImGui::TableNextColumn();
                ImGui::Text("0x%08X", mem.readIORegister(row.addr));
            }
            ImGui::EndTable();
        }
    }

    bool writeRuntimeLogDump(const std::filesystem::path &path,
                             const std::vector<ps2_log::RuntimeLogEntry> &entries,
                             ImGuiTextFilter *filter,
                             std::string &error)
    {
        try
        {
            std::ofstream out(path, std::ios::out | std::ios::trunc);
            if (!out.is_open())
            {
                error = "failed to open dump path";
                return false;
            }

            out << "PS2 runtime log dump\n";
            out << "entries=" << entries.size() << "\n";
            out << "filter=" << (filter && filter->IsActive() ? filter->InputBuf : "<none>") << "\n";
            out << "ps2_log_txt=" << ps2_log::log_path() << "\n";
            out << "\n";
            out << "seq\ttext\n";

            for (const ps2_log::RuntimeLogEntry &entry : entries)
            {
                if (filter && filter->IsActive() && !filter->PassFilter(entry.text.c_str()))
                {
                    continue;
                }
                out << entry.seq << '\t' << entry.text;
                if (entry.text.empty() || entry.text.back() != '\n')
                {
                    out << '\n';
                }
            }
            return true;
        }
        catch (const std::exception &e)
        {
            error = e.what();
            return false;
        }
    }

    void drawLogsTab()
    {
        static ImGuiTextFilter s_logFilter;
        static bool s_autoScroll = true;
        static bool s_wrapText = false;
        static bool s_latestFirst = false;
        static std::string s_lastLogDumpPath;
        static std::string s_lastLogDumpError;

        bool paused = ps2_log::is_runtime_log_paused();
        std::vector<ps2_log::RuntimeLogEntry> entries = ps2_log::snapshot_runtime_log_entries();

        ImGui::SeparatorText("Runtime log ring buffer");
        ImGui::Text("Entries: %zu / %zu%s", entries.size(), ps2_log::kMaxRuntimeLogEntries, paused ? " (paused)" : "");
        ImGui::TextDisabled("Captures RUNTIME_LOG(...) calls. Direct std::cerr/std::cout writes are still console-only unless routed through RUNTIME_LOG.");
        ImGui::TextDisabled("Aggressive call trace file: %s", ps2_log::log_path().c_str());

        if (ImGui::Button("Clear logs"))
        {
            ps2_log::clear_runtime_log_entries();
            entries.clear();
        }
        ImGui::SameLine();
        if (ImGui::Checkbox("Pause capture", &paused))
        {
            ps2_log::set_runtime_log_paused(paused);
        }
        ImGui::SameLine();
        ImGui::Checkbox("Auto-scroll", &s_autoScroll);
        ImGui::SameLine();
        ImGui::Checkbox("Wrap", &s_wrapText);
        ImGui::SameLine();
        ImGui::Checkbox("Latest first", &s_latestFirst);

        s_logFilter.Draw("Filter", 260.0f);
        ImGui::SameLine();
        if (ImGui::Button("Copy visible"))
        {
            std::ostringstream out;
            auto appendEntry = [&](const ps2_log::RuntimeLogEntry &entry)
            {
                if (s_logFilter.IsActive() && !s_logFilter.PassFilter(entry.text.c_str()))
                {
                    return;
                }
                out << entry.seq << '\t' << entry.text;
                if (entry.text.empty() || entry.text.back() != '\n')
                {
                    out << '\n';
                }
            };

            if (s_latestFirst)
            {
                for (auto it = entries.rbegin(); it != entries.rend(); ++it)
                {
                    appendEntry(*it);
                }
            }
            else
            {
                for (const ps2_log::RuntimeLogEntry &entry : entries)
                {
                    appendEntry(entry);
                }
            }
            const std::string text = out.str();
            ImGui::SetClipboardText(text.c_str());
        }
        ImGui::SameLine();
        if (ImGui::Button("Dump logs TXT"))
        {
            s_lastLogDumpError.clear();
            const std::filesystem::path dumpPath = makeDebugDumpPath("runtime_log", 0u);
            if (writeRuntimeLogDump(dumpPath, entries, &s_logFilter, s_lastLogDumpError))
            {
                s_lastLogDumpPath = dumpPath.string();
                ImGui::SetClipboardText(s_lastLogDumpPath.c_str());
            }
            else
            {
                s_lastLogDumpPath.clear();
            }
        }

        if (!s_lastLogDumpPath.empty())
        {
            ImGui::TextDisabled("Last dump: %s", s_lastLogDumpPath.c_str());
        }
        if (!s_lastLogDumpError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "Dump failed: %s", s_lastLogDumpError.c_str());
        }

        ImGui::Separator();
        const ImGuiTableFlags tableFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_ScrollX;
        if (ImGui::BeginTable("runtime_logs", 2, tableFlags, ImVec2(0, 430)))
        {
            ImGui::TableSetupColumn("Seq", ImGuiTableColumnFlags_WidthFixed, 80.0f);
            ImGui::TableSetupColumn("Text", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableHeadersRow();

            auto drawEntry = [&](const ps2_log::RuntimeLogEntry &entry)
            {
                if (s_logFilter.IsActive() && !s_logFilter.PassFilter(entry.text.c_str()))
                {
                    return;
                }

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::Text("%llu", static_cast<unsigned long long>(entry.seq));
                ImGui::TableNextColumn();
                if (s_wrapText)
                {
                    ImGui::TextWrapped("%s", entry.text.c_str());
                }
                else
                {
                    ImGui::TextUnformatted(entry.text.c_str());
                }
            };

            if (s_latestFirst)
            {
                for (auto it = entries.rbegin(); it != entries.rend(); ++it)
                {
                    drawEntry(*it);
                }
            }
            else
            {
                for (const ps2_log::RuntimeLogEntry &entry : entries)
                {
                    drawEntry(entry);
                }
            }

            if (s_autoScroll && !s_latestFirst && ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4.0f)
            {
                ImGui::SetScrollHereY(1.0f);
            }
            ImGui::EndTable();
        }
    }

    void drawSettingsTab(bool devMode)
    {
        static std::string s_iniStatus;
        basara::settings::init();

        const ps2x::gs_dump::ReplaySnapshot replaySnap = ps2x::gs_dump::getReplaySnapshot();
        if (replaySnap.active)
        {
            drawGsReplayControlsBlock(replaySnap, true);
        }

        ImGui::SeparatorText(uiT("Bahasa / Language", "Language / Bahasa"));
        {
            int uiIdx = (basara::settings::uiLanguage() == 2) ? 1 : 0;
            const char *uiItems[] = {"Bahasa Indonesia", "English"};
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::Combo(uiT("Bahasa Antarmuka (F1)###ui_lang", "Interface Language (F1)###ui_lang"), &uiIdx, uiItems, 2))
            {
                basara::settings::setUiLanguage(uiIdx == 1 ? 2 : 1);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            ImGui::SameLine();
            int txtLang = basara::settings::textLanguage();
            const char *txtItems[] = {uiT("Asli (JP)", "Original (JP)"), "Bahasa Indonesia", "English"};
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::Combo(uiT("Bahasa Teks Game###text_lang", "In-Game Text###text_lang"), &txtLang, txtItems, 3))
            {
                basara::settings::setTextLanguage(txtLang);
                basara::settings::saveIniFile(&s_iniStatus);
            }

            int subLang = basara::settings::subtitleLang();
            const char *kSubLangs[] = {uiT("Mati", "Off"), "Bahasa Indonesia", "English"};
            ImGui::SetNextItemWidth(200.0f);
            if (ImGui::Combo(uiT("Bahasa Subtitle###sub_lang", "Subtitles###sub_lang"), &subLang, kSubLangs, 3))
            {
                basara::settings::setSubtitleLang(subLang);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            if (devMode)
            {
                ImGui::SameLine();
                bool logUntr = basara::settings::logUntranslatedStrings();
                if (ImGui::Checkbox(uiT("Catat Teks Belum Diterjemahkan###log_untr", "Log Untranslated Strings###log_untr"), &logUntr))
                {
                    basara::settings::setLogUntranslatedStrings(logUntr);
                    basara::settings::saveIniFile(&s_iniStatus);
                }
            }
        }

        ImGui::SeparatorText(uiT("Preset Cepat (Sekali Klik)", "One-Click Presets"));
        if (ImGui::Button(uiT("Ringan (iGPU / 1x)###pre_light", "Light (iGPU / 1x)###pre_light")))
        {
            basara::settings::setAspectMode(1);
            basara::settings::setTrueWidescreen3d(true);
            basara::settings::setKeepHud43(true);
            basara::settings::setFmvBlurSidebars(true);
            basara::settings::setUpscale(1.0f);
            basara::settings::setAnisotropy(2);
            basara::settings::setPresentFilter(0);
            basara::settings::setSpriteUpscale(0);
            basara::settings::setMipmaps3d(true);
            basara::settings::setSsao(0);
            basara::settings::setHdrBloom(false);
            basara::settings::setTonemap(0);
            basara::settings::setDrawDistance(0);
            basara::settings::setDisableMotionBlur(false);
            basara::settings::setDepthFog(0);
            basara::settings::setRimLight(0);
            basara::settings::setWaterContactFx(false);
            basara::settings::setVfxBloomBoost(false);
            basara::settings::setFixZFighting(true);
            basara::settings::setFramePacing(true);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Seimbang (2x)###pre_bal", "Balanced (2x)###pre_bal")))
        {
            basara::settings::setAspectMode(1);
            basara::settings::setTrueWidescreen3d(true);
            basara::settings::setKeepHud43(true);
            basara::settings::setFmvBlurSidebars(true);
            basara::settings::setUpscale(2.0f);
            basara::settings::setAnisotropy(4);
            basara::settings::setPresentFilter(1);
            basara::settings::setSpriteUpscale(0);
            basara::settings::setMipmaps3d(true);
            basara::settings::setSsao(0);
            basara::settings::setHdrBloom(false);
            basara::settings::setTonemap(0);
            basara::settings::setDrawDistance(1);
            basara::settings::setDisableMotionBlur(true);
            basara::settings::setDepthFog(1);
            basara::settings::setRimLight(1);
            basara::settings::setWaterContactFx(false);
            basara::settings::setVfxBloomBoost(false);
            basara::settings::setFixZFighting(true);
            basara::settings::setFramePacing(true);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("HD Remaster (3x)###pre_hd", "HD Remaster (3x)###pre_hd")))
        {
            basara::settings::setAspectMode(1);
            basara::settings::setTrueWidescreen3d(true);
            basara::settings::setKeepHud43(true);
            basara::settings::setFmvBlurSidebars(true);
            basara::settings::setUpscale(3.0f);
            basara::settings::setAnisotropy(8);
            basara::settings::setPresentFilter(1);
            basara::settings::setMipmaps3d(true);
            basara::settings::setSsao(1);
            basara::settings::setHdrBloom(true);
            basara::settings::setTonemap(1);
            basara::settings::setDrawDistance(1);
            basara::settings::setDisableMotionBlur(true);
            basara::settings::setDepthFog(1);
            basara::settings::setRimLight(1);
            basara::settings::setWaterContactFx(true);
            basara::settings::setVfxBloomBoost(true);
            basara::settings::setFixZFighting(true);
            basara::settings::setFramePacing(true);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::TextDisabled("%s", uiT("Ringan: aman untuk laptop/iGPU | Seimbang: 2x jernih | HD Remaster: 3x + efek penuh",
                                      "Light: best for laptops/iGPU | Balanced: crisp 2x | HD Remaster: 3x + full FX"));

        ImGui::SeparatorText(uiT("Tampilan & Layar Lebar", "Display & Widescreen"));
        int aspect = basara::settings::aspectMode();
        const char *aspectItems[] = {
            uiT("4:3 (Asli)", "4:3 (Original)"),
            "16:9 (Widescreen)",
            uiT("Penuh (Stretch)", "Fill Window (Stretch)"),
            "21:9 (Ultrawide)"};
        if (ImGui::Combo(uiT("Rasio Aspek (F2)###aspect", "Aspect Ratio (F2)###aspect"), &aspect, aspectItems, 4))
        {
            basara::settings::setAspectMode(aspect);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        if (aspect == 1 || aspect == 3)
        {
            bool w3d = basara::settings::trueWidescreen3d();
            if (ImGui::Checkbox(uiT("Widescreen 3D Hor+ Asli (FOV proporsional)###w3d",
                                    "True 3D Widescreen Hor+ (proportional 3D camera FOV)###w3d"), &w3d))
            {
                basara::settings::setTrueWidescreen3d(w3d);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            if (w3d)
            {
                bool hud43 = basara::settings::keepHud43();
                if (ImGui::Checkbox(uiT("Jaga HUD 2D di 4:3 (posisi tengah)###hud43",
                                        "Keep 2D HUD 4:3 (center 2D HUD inside widescreen)###hud43"), &hud43))
                {
                    basara::settings::setKeepHud43(hud43);
                    basara::settings::saveIniFile(&s_iniStatus);
                }
            }
            bool fmvBlur = basara::settings::fmvBlurSidebars();
            if (ImGui::Checkbox(uiT("Sidebar Blur FMV 4:3###fmvblur",
                                    "Blurred Sidebars on 4:3 FMV Cutscenes###fmvblur"), &fmvBlur))
            {
                basara::settings::setFmvBlurSidebars(fmvBlur);
                basara::settings::saveIniFile(&s_iniStatus);
            }
        }

        int camFov = basara::settings::cameraFov();
        if (ImGui::SliderInt(uiT("Sudut Pandang Kamera (FOV)###fov", "Camera Field of View (FOV)###fov"), &camFov, 85, 135, "%d%%"))
        {
            basara::settings::setCameraFov(camFov);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        const float scaleVal = basara::settings::upscale();
        const float scaleVals[7] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 8.0f};
        const char *scaleItems[7] = {
            uiT("1x (Asli)", "1x (Native)"), "2x (HD)", "3x (FHD)", "4x (UHD)", "5x (SSAA)", "6x (SSAA)", "8x (SSAA)"};
        int scaleIdx = 1;
        for (int si = 0; si < 7; ++si)
        {
            if (std::fabs(scaleVal - scaleVals[si]) < 0.25f)
            {
                scaleIdx = si;
                break;
            }
        }
        if (ImGui::Combo(uiT("Resolusi Internal GS###gsupsc", "Internal GS Scale###gsupsc"), &scaleIdx, scaleItems, 7))
        {
            basara::settings::setUpscale(scaleVals[scaleIdx]);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::TextDisabled("  %s", uiT("(4x+ berat di iGPU — pilih 1x/2x untuk laptop)", "(4x+ heavy on iGPU — use 1x/2x on laptops)"));

        int pFilter = basara::settings::presentFilter();
        const char *pFilterItems[] = {"Bilinear", "Lanczos", "FSR1"};
        if (ImGui::Combo(uiT("Skala Tampilan###pfilt", "Present Scaling###pfilt"), &pFilter, pFilterItems, 3))
        {
            basara::settings::setPresentFilter(pFilter);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        int spUp = basara::settings::spriteUpscale();
        const char *spUpItems[] = {uiT("Mati", "Off"), "Super-xBR"};
        if (ImGui::Combo(uiT("Peningkatan Sprite 2D###spup", "2D Sprite Upscale###spup"), &spUp, spUpItems, 2))
        {
            basara::settings::setSpriteUpscale(spUp);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        bool mip3d = basara::settings::mipmaps3d();
        if (ImGui::Checkbox(uiT("Mipmap 3D & Filter Trilinear###mip3d", "3D Mipmaps & Trilinear###mip3d"), &mip3d))
        {
            basara::settings::setMipmaps3d(mip3d);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        int ssaoMode = basara::settings::ssao();
        const char *ssaoItems[] = {uiT("Mati", "Off"), uiT("Rendah", "Low"), uiT("Tinggi", "High")};
        if (ImGui::Combo(uiT("Ambient Occlusion (SSAO)###ssao", "Ambient Occlusion (SSAO)###ssao"), &ssaoMode, ssaoItems, 3))
        {
            basara::settings::setSsao(ssaoMode);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", uiT("(dampak FPS sedang-berat)", "(moderate-heavy FPS impact)"));

        bool hdrBloom = basara::settings::hdrBloom();
        if (ImGui::Checkbox("HDR Bloom (Dual-Kawase)", &hdrBloom))
        {
            basara::settings::setHdrBloom(hdrBloom);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("%s", uiT("(dampak FPS ringan-sedang)", "(light-moderate FPS impact)"));
        ImGui::SameLine();
        int tmMode = basara::settings::tonemap();
        const char *tmItems[] = {uiT("Mati", "Off"), "ACES", "Filmic"};
        ImGui::SetNextItemWidth(160.0f);
        if (ImGui::Combo("Tone Mapping###tonemap", &tmMode, tmItems, 3))
        {
            basara::settings::setTonemap(tmMode);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        int drawDist = basara::settings::drawDistance();
        const char *ddItems[] = {uiT("Bawaan (1.0x)", "Default (1.0x)"), uiT("Jauh (1.25x)", "Extended (1.25x)"), uiT("Maksimal (1.5x)", "Far (1.5x)")};
        if (ImGui::Combo(uiT("Jarak Render###drawd", "Draw Distance###drawd"), &drawDist, ddItems, 3))
        {
            basara::settings::setDrawDistance(drawDist);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        bool noBlur = basara::settings::disableMotionBlur();
        if (ImGui::Checkbox(uiT("Matikan Motion Blur PS2###noblur", "Disable PS2 Motion Blur###noblur"), &noBlur))
        {
            basara::settings::setDisableMotionBlur(noBlur);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        int depthFog = basara::settings::depthFog();
        const char *fogItems[] = {uiT("Mati", "Off"), uiT("Otomatis Per-Stage", "Auto Per-Stage"), uiT("Atmosferik Kuat", "Atmospheric Strong")};
        if (ImGui::Combo(uiT("Kabut Kedalaman (Depth Fog)###dfog", "Atmospheric Depth Fog###dfog"), &depthFog, fogItems, 3))
        {
            basara::settings::setDepthFog(depthFog);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        int rimLight = basara::settings::rimLight();
        const char *rimItems[] = {uiT("Mati", "Off"), uiT("Halus", "Subtle"), uiT("Tegas", "Bold")};
        if (ImGui::Combo(uiT("Cahaya Siluet 3D (Rim Light)###riml", "3D Screen-Space Rim Light###riml"), &rimLight, rimItems, 3))
        {
            basara::settings::setRimLight(rimLight);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        bool wcFx = basara::settings::waterContactFx();
        if (ImGui::Checkbox(uiT("Bayangan Kontak & Kilap Lantai###wcfx", "Contact Shadow & Wet Sheen###wcfx"), &wcFx))
        {
            basara::settings::setWaterContactFx(wcFx);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        bool vfxB = basara::settings::vfxBloomBoost();
        if (ImGui::Checkbox(uiT("Pendar VFX Elemen###vfxb", "Elemental VFX Bloom Boost###vfxb"), &vfxB))
        {
            basara::settings::setVfxBloomBoost(vfxB);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        bool fixZf = basara::settings::fixZFighting();
        if (ImGui::Checkbox(uiT("Perbaikan Z-Fighting Jauh###fixz", "Fix Distant Z-Fighting###fixz"), &fixZf))
        {
            basara::settings::setFixZFighting(fixZf);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        bool fPace = basara::settings::framePacing();
        if (ImGui::Checkbox(uiT("Sinkron Frame 59.94 Hz###fpace", "59.94 Hz Frame Pacing###fpace"), &fPace))
        {
            basara::settings::setFramePacing(fPace);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        bool halfPixelBloom = basara::settings::halfPixelBloom();
        if (ImGui::Checkbox(uiT("Offset Bloom Setengah Piksel###hpbloom", "Half-Pixel Bloom Offset (SLPM-66447 fix)###hpbloom"), &halfPixelBloom))
        {
            basara::settings::setHalfPixelBloom(halfPixelBloom);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        int gsBridgeMode = basara::settings::pcsx2GsMode();
        const char *gsBridgeItems[] = {
            uiT("OpenGL Bawaan (Default)", "Built-in OpenGL (Default)"),
            uiT("Jembatan PCSX2: Vulkan (don_gs.dll, restart)", "PCSX2 Bridge: Vulkan (don_gs.dll, restart)"),
            uiT("Jembatan PCSX2: Software (don_gs.dll, restart)", "PCSX2 Bridge: Software (don_gs.dll, restart)")};
        if (ImGui::Combo(uiT("Backend Renderer GS###gsbe", "GS Renderer Backend###gsbe"), &gsBridgeMode, gsBridgeItems, 3))
        {
            basara::settings::setPcsx2GsMode(gsBridgeMode);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        if (gsBridgeMode != 0)
        {
            int pBlend = basara::settings::pcsx2Blending();
            const char *blendItems[] = {"Minimum", "Basic (Default)", "Medium", "High", "Full", "Maximum"};
            if (ImGui::Combo("PCSX2 Blending Accuracy", &pBlend, blendItems, 6))
            {
                basara::settings::setPcsx2Blending(pBlend);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            int pPre = basara::settings::pcsx2TexPreload();
            const char *preItems[] = {"Off", "Partial", "Full (Default)"};
            if (ImGui::Combo("PCSX2 Texture Preloading", &pPre, preItems, 3))
            {
                basara::settings::setPcsx2TexPreload(pPre);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            int pDith = basara::settings::pcsx2Dithering();
            const char *dithItems[] = {"Off", "Scaled", "Unscaled (Default)"};
            if (ImGui::Combo("PCSX2 Dithering", &pDith, dithItems, 3))
            {
                basara::settings::setPcsx2Dithering(pDith);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            int pRound = basara::settings::pcsx2RoundSprite();
            const char *roundItems[] = {"Off (Default)", "Half", "Full"};
            if (ImGui::Combo("PCSX2 Round Sprite", &pRound, roundItems, 3))
            {
                basara::settings::setPcsx2RoundSprite(pRound);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            bool pAlign = basara::settings::pcsx2AlignSprite();
            if (ImGui::Checkbox("PCSX2 Align Sprite", &pAlign))
            {
                basara::settings::setPcsx2AlignSprite(pAlign);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            ImGui::SameLine();
            bool pMerge = basara::settings::pcsx2MergePpSprite();
            if (ImGui::Checkbox("PCSX2 Merge Sprite", &pMerge))
            {
                basara::settings::setPcsx2MergePpSprite(pMerge);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            const int triIdxMap[4] = {-1, 0, 1, 2};
            const char *triItems[] = {"Automatic (Default)", "Off", "PS2", "Forced"};
            int triIdx = 0;
            for (int ti = 0; ti < 4; ++ti)
            {
                if (basara::settings::pcsx2TrilinearFilter() == triIdxMap[ti])
                {
                    triIdx = ti;
                    break;
                }
            }
            if (ImGui::Combo("PCSX2 Trilinear Filter", &triIdx, triItems, 4))
            {
                basara::settings::setPcsx2TrilinearFilter(triIdxMap[triIdx]);
                basara::settings::saveIniFile(&s_iniStatus);
            }
        }

        float casPct = basara::settings::casSharpen() * 100.0f;
        if (ImGui::SliderFloat("CAS Sharpening (%)", &casPct, 0.0f, 100.0f, "%.0f%%"))
        {
            basara::settings::setCasSharpen(casPct / 100.0f);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        const int anisoValues[5] = {0, 2, 4, 8, 16};
        const char *anisoItems[] = {"Off", "2x", "4x", "8x", "16x"};
        const int curAniso = basara::settings::anisotropy();
        int anisoIdx = 0;
        for (int i = 0; i < 5; ++i)
        {
            if (curAniso == anisoValues[i])
            {
                anisoIdx = i;
                break;
            }
        }
        if (ImGui::Combo("Anisotropic Filtering", &anisoIdx, anisoItems, 5))
        {
            basara::settings::setAnisotropy(anisoValues[anisoIdx]);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        bool fxaa = basara::settings::fxaa();
        if (ImGui::Checkbox("FXAA Anti-Aliasing", &fxaa))
        {
            basara::settings::setFxaa(fxaa);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        bool shadeBoost = basara::settings::shadeBoost();
        if (ImGui::Checkbox("ShadeBoost Color Grading", &shadeBoost))
        {
            basara::settings::setShadeBoost(shadeBoost);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        if (shadeBoost)
        {
            int brt = basara::settings::brightness();
            if (ImGui::SliderInt("Brightness", &brt, 0, 100, "%d%%"))
            {
                basara::settings::setBrightness(brt);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            int con = basara::settings::contrast();
            if (ImGui::SliderInt("Contrast", &con, 0, 100, "%d%%"))
            {
                basara::settings::setContrast(con);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            int sat = basara::settings::saturation();
            if (ImGui::SliderInt("Saturation", &sat, 0, 100, "%d%%"))
            {
                basara::settings::setSaturation(sat);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            int gam = basara::settings::gamma();
            if (ImGui::SliderInt("Gamma", &gam, 10, 100, "%d%%"))
            {
                basara::settings::setGamma(gam);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            if (ImGui::Button("Reset ShadeBoost (50%)"))
            {
                basara::settings::setBrightness(50);
                basara::settings::setContrast(50);
                basara::settings::setSaturation(50);
                basara::settings::setGamma(50);
                basara::settings::saveIniFile(&s_iniStatus);
            }
        }

        bool pauseOnMenu = basara::settings::pauseOnMenu();
        if (ImGui::Checkbox(uiT("Jeda Game & Audio saat Menu F1 Terbuka###pause_m",
                                "Pause Game & Audio when F1 Menu Open###pause_m"), &pauseOnMenu))
        {
            basara::settings::setPauseOnMenu(pauseOnMenu);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        ImGui::SeparatorText(uiT("Filter Layar, Mod & Discord", "Screen Filter, Mods & Discord"));
        {
            int preset = basara::settings::postPreset();
            const char *kPresets[] = {uiT("Normal", "Default"), uiT("Kontras", "Contrast"), "CRT", uiT("Klasik", "Classic")};
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::Combo(uiT("Filter Layar###ppr", "Screen Filter###ppr"), &preset, kPresets, 4))
            {
                basara::settings::setPostPreset(preset);
                basara::settings::saveIniFile(&s_iniStatus);
            }
        }
        {
            bool modsOn = basara::settings::modsEnabled();
            if (ImGui::Checkbox(uiT("Aktifkan Folder Mod (mods/)###mods_en", "Enable Mods Folder (mods/)###mods_en"), &modsOn))
            {
                basara::settings::setModsEnabled(modsOn);
                basara::settings::requestModsReload();
                basara::settings::saveIniFile(&s_iniStatus);
            }
            ImGui::SameLine();
            if (ImGui::Button(uiT("Muat Ulang Mod###mods_rel", "Reload Mods###mods_rel")))
            {
                basara::settings::requestModsReload();
            }
            ImGui::SameLine();
            bool rpcOn = basara::settings::discordRpc();
            if (ImGui::Checkbox("Discord Rich Presence", &rpcOn))
            {
                basara::settings::setDiscordRpc(rpcOn);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            ImGui::SameLine();
            bool logClips = basara::settings::logAudioClips();
            if (ImGui::Checkbox(uiT("Catat ID Klip Suara###log_clips", "Log Voice Clip IDs###log_clips"), &logClips))
            {
                basara::settings::setLogAudioClips(logClips);
                basara::settings::saveIniFile(&s_iniStatus);
            }
            const auto clips = basara::subtitles::recentClips();
            if (!clips.empty() && ImGui::TreeNode(uiT("ID Klip Suara / Dialog Terbaru (translations/subtitles/*.json)###clips_tree",
                                                      "Recent Voice / Dialog Clip IDs (for translations/subtitles/*.json)###clips_tree")))
            {
                for (const auto &c : clips)
                {
                    ImGui::Text("%s (%u bytes) %s", c.key.c_str(), c.byteSize, c.matched ? "[MATCH]" : "");
                }
                ImGui::TreePop();
            }
        }

        bool vsync = basara::settings::vsync();
        if (ImGui::Checkbox("VSync", &vsync))
        {
            basara::settings::setVsync(vsync);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        const bool isFs = IsWindowFullscreen();
        if (ImGui::Button(isFs ? uiT("Keluar Fullscreen (F11)###fs_btn", "Exit Fullscreen (F11)###fs_btn")
                               : uiT("Layar Penuh (F11)###fs_btn", "Enter Fullscreen (F11)###fs_btn")))
        {
            basara::settings::requestFullscreenToggle();
        }

        ImGui::SeparatorText(uiT("Suara (Audio)", "Audio"));
        float volPct = basara::settings::masterVolume() * 100.0f;
        if (ImGui::SliderFloat(uiT("Volume Utama (%)###vol_m", "Master Audio Volume (%)###vol_m"), &volPct, 0.0f, 100.0f, "%.0f%%"))
        {
            const float norm = volPct / 100.0f;
            basara::settings::setMasterVolume(norm);
            ps2x::audio::setMasterAudioVolume(norm);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        float bgmPct = basara::settings::bgmVolume() * 100.0f;
        if (ImGui::SliderFloat(uiT("Volume Musik BGM (SPU2 Core 0)###vol_b", "BGM Volume (SPU2 Core 0)###vol_b"), &bgmPct, 0.0f, 100.0f, "%.0f%%"))
        {
            const float norm = bgmPct / 100.0f;
            basara::settings::setBgmVolume(norm);
            ps2x::spu2::setCoreGain(0, norm);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        float sfxPct = basara::settings::sfxVolume() * 100.0f;
        if (ImGui::SliderFloat(uiT("Volume Efek & Suara (SPU2 Core 1)###vol_s", "SFX & Voice Volume (SPU2 Core 1)###vol_s"), &sfxPct, 0.0f, 100.0f, "%.0f%%"))
        {
            const float norm = sfxPct / 100.0f;
            basara::settings::setSfxVolume(norm);
            ps2x::spu2::setCoreGain(1, norm);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        ImGui::SeparatorText(uiT("Stik & Input 2 Pemain", "Controller & 2-Player Input"));
        bool rumble = basara::settings::rumble();
        if (ImGui::Checkbox(uiT("Getaran Stik / Rumble (XInput)###rumble", "Controller Vibration / Rumble (XInput)###rumble"), &rumble))
        {
            ps2SetPadRumbleEnabled(rumble);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        if (rumble)
        {
            int rStr = basara::settings::rumbleStrength();
            if (ImGui::SliderInt(uiT("Kekuatan Getaran (%)###rstr", "Vibration Strength (%)###rstr"), &rStr, 10, 100, "%d%%"))
            {
                basara::settings::setRumbleStrength(rStr);
                basara::settings::saveIniFile(&s_iniStatus);
            }
        }
        bool ff = basara::settings::fastForward();
        if (ImGui::Checkbox(uiT("Fast-Forward Turbo (Tahan Tab di game)###ffwd", "Fast-Forward Turbo (Hold Tab in-game)###ffwd"), &ff))
        {
            basara::settings::setFastForward(ff);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        int ffSpd = basara::settings::fastForwardSpeed();
        ImGui::SetNextItemWidth(110.0f);
        if (ImGui::SliderInt(uiT("Kecepatan###ffspd", "Speed###ffspd"), &ffSpd, 2, 4, "%dx"))
        {
            basara::settings::setFastForwardSpeed(ffSpd);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        bool p2First = basara::settings::p2FirstGamepad();
        if (ImGui::Checkbox(uiT("Mode 2P: P1 Keyboard + P2 Stik #1###p2f", "2P Mode: P1 Keyboard + P2 Gamepad #1###p2f"), &p2First))
        {
            ps2SetPadP2UsesFirstGamepad(p2First);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::TextDisabled("%s", uiT("Bawaan: P1 = Stik #1 + Keyboard, P2 = Stik #2. Aktifkan opsi di atas jika main 2P pakai 1 Stik + Keyboard.",
                                      "Default: P1 = Pad #1 + Keyboard, P2 = Pad #2. Toggle above if playing 2P with 1 Pad + Keyboard."));

        float dzPct = basara::settings::stickDeadzone() * 100.0f;
        if (ImGui::SliderFloat(uiT("Deadzone Stik Analog (%)###dz", "Analog Stick Deadzone (%)###dz"), &dzPct, 0.0f, 35.0f, "%.0f%%"))
        {
            basara::settings::setStickDeadzone(dzPct / 100.0f);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        float stickScale = basara::settings::stickScale();
        if (ImGui::SliderFloat(uiT("Sensitivitas Stik Analog###ss", "Analog Stick Sensitivity###ss"), &stickScale, 0.50f, 1.60f, "%.2fx"))
        {
            basara::settings::setStickScale(stickScale);
            basara::settings::saveIniFile(&s_iniStatus);
        }

        ImGui::SeparatorText(uiT("Diagnostik & Black Box Bug Catcher", "Diagnostics & Black Box Bug Catcher"));
        bool autoBug = basara::settings::autoBugCapture();
        if (ImGui::Checkbox(uiT("Rekam Bug Otomatis (anomali / stutter / macet / crash)###abc",
                                "Auto Bug Catcher (anomaly / stutter / hang / crash)###abc"), &autoBug))
        {
            basara::settings::setAutoBugCapture(autoBug);
            ps2x::bug_catcher::blackBoxSetEnabled(autoBug);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Simpan Bundel Bug (F9)###capbug", "Capture Bug Bundle (F9)###capbug")))
        {
            ps2x::bug_catcher::requestManualCapture();
        }
        const ps2x::bug_catcher::BugCatcherStatus bcCfgSt = ps2x::bug_catcher::getStatus();
        ImGui::TextDisabled(uiT("Tersimpan manual: %u | Otomatis: %u / %u (jeda 60d + dedup)",
                                "Manual saved: %u | Auto saved: %u / %u (60s cooldown + dedup)"),
                            bcCfgSt.manualCount, bcCfgSt.autoCount, bcCfgSt.autoLimit);

        ImGui::SeparatorText("PINE IPC Server (PCSX2 Protocol)");
        bool pineOn = basara::settings::pineEnabled();
        if (ImGui::Checkbox(uiT("Aktifkan Server PINE IPC (127.0.0.1 TCP)###pine_en",
                                "Enable PINE IPC Server (127.0.0.1 TCP)###pine_en"), &pineOn))
        {
            basara::settings::setPineEnabled(pineOn);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        int pineSlot = basara::settings::pineSlot();
        ImGui::SetNextItemWidth(160.0f);
        if (ImGui::InputInt("Port/Slot PINE###pineslot", &pineSlot, 1, 10))
        {
            basara::settings::setPineSlot(pineSlot);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        const ps2x::pine::PineStatus pineSt = ps2x::pine::getStatus();
        ImGui::TextDisabled("State: %s | Port: %d | Clients: %u | Conns: %llu | Requests: %llu",
                            pineSt.listening ? "LISTENING" : (pineOn ? "STARTING" : "OFF"),
                            pineSt.slot,
                            pineSt.activeClients,
                            static_cast<unsigned long long>(pineSt.totalConnections),
                            static_cast<unsigned long long>(pineSt.requestsHandled));
        if (!pineSt.lastError.empty())
        {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "PINE Error: %s", pineSt.lastError.c_str());
        }

        ImGui::SeparatorText(uiT("Tekstur HD (Dump & Penggantian Async)", "HD Textures (Dump & Async Replace)"));
        bool dumpTex = basara::settings::dumpTextures();
        if (ImGui::Checkbox(uiT("Dump Tekstur (PNG)###dumptex", "Dump Textures (PNG)###dumptex"), &dumpTex))
        {
            basara::settings::setDumpTextures(dumpTex);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        bool replTex = basara::settings::loadReplacementTextures();
        if (ImGui::Checkbox(uiT("Muat Tekstur Pengganti###repltex", "Load Replacement Textures###repltex"), &replTex))
        {
            basara::settings::setLoadReplacementTextures(replTex);
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Muat Ulang Peta Tekstur###reltex", "Reload Replacement Map###reltex")))
        {
            basara::settings::requestTextureReload();
        }
        const ps2x::tex_repl::TextureReplacementStatus texSt = ps2x::tex_repl::getStatus();
        ImGui::TextDisabled("Dir: %s | Dumped: %u | Indexed: %u | CPU Ready: %u | Pending: %u | Active GL: %u (%.2f MB)",
                            texSt.baseDir.empty() ? "textures/SLPM-66848" : texSt.baseDir.c_str(),
                            texSt.dumpedCount,
                            texSt.indexedFiles,
                            texSt.loadedCpuCount,
                            texSt.pendingAsyncCount,
                            texSt.activeGlCount,
                            static_cast<double>(texSt.glBytes) / (1024.0 * 1024.0));
        if (!texSt.lastReplacedFile.empty())
        {
            ImGui::TextDisabled("Last replaced: %s", texSt.lastReplacedFile.c_str());
        }
        if (!texSt.lastDumpedFile.empty())
        {
            ImGui::TextDisabled("Last dumped: %s", texSt.lastDumpedFile.c_str());
        }

        ImGui::SeparatorText(uiT("File Konfigurasi (basara2.ini)", "Configuration File (basara2.ini)"));
        ImGui::TextDisabled("Path: %s", basara::settings::iniPath().c_str());
        if (ImGui::Button(uiT("Simpan basara2.ini###saveini", "Save basara2.ini###saveini")))
        {
            basara::settings::saveIniFile(&s_iniStatus);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Muat Ulang basara2.ini###loadini", "Reload basara2.ini###loadini")))
        {
            if (basara::settings::loadIniFile(&s_iniStatus))
            {
                ps2x::audio::setMasterAudioVolume(basara::settings::masterVolume());
                ps2x::spu2::setCoreGain(0, basara::settings::bgmVolume());
                ps2x::spu2::setCoreGain(1, basara::settings::sfxVolume());
                ps2SetPadRumbleEnabled(basara::settings::rumble());
                ps2SetPadP2UsesFirstGamepad(basara::settings::p2FirstGamepad());
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Reset Bawaan###rstini", "Reset Defaults###rstini")))
        {
            basara::settings::resetDefaults();
            ps2x::audio::setMasterAudioVolume(basara::settings::masterVolume());
            ps2x::spu2::setCoreGain(0, basara::settings::bgmVolume());
            ps2x::spu2::setCoreGain(1, basara::settings::sfxVolume());
            ps2SetPadRumbleEnabled(basara::settings::rumble());
            ps2SetPadP2UsesFirstGamepad(basara::settings::p2FirstGamepad());
            basara::settings::saveIniFile(&s_iniStatus);
        }
        if (!s_iniStatus.empty())
        {
            ImGui::TextUnformatted(s_iniStatus.c_str());
        }
        ImGui::Separator();
        ImGui::TextDisabled("%s", uiT("Pintasan: F1 atau Select+Start = Menu | F2 = Aspek 4:3/16:9/Fill/21:9 | F9 = Rekam Bug | F11 / Alt+Enter = Fullscreen",
                                      "Hotkeys: F1 or Pad Select+Start = Menu | F2 = Aspect 4:3/16:9/Fill/21:9 | F9 = Bug Bundle | F11 / Alt+Enter = Fullscreen"));
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::TextColored(ImVec4(0.93f, 0.78f, 0.44f, 1.0f), "%s",
                           uiT("Translated by krixsan  \xC2\xB7  Proyek Fan 100% Gratis (Dilarang Dijual)",
                               "Translated by krixsan  \xC2\xB7  100% Free Fan Project (Not for Sale)"));
        if (basara::boss_mod::is_boss_mod_active())
        {
            const auto bcfg = basara::boss_mod::get_config();
            ImGui::TextColored(ImVec4(0.93f, 0.78f, 0.44f, 1.0f), "Boss Mod by Schryzon  \xC2\xB7  %s",
                               basara::boss_mod::get_difficulty_name(bcfg.boss_difficulty));
        }
        if (ImGui::SmallButton(uiT("Discord Server (Diskusi & Mod)###f1_dc", "Discord Server (Community & Mods)###f1_dc")))
        {
            OpenURL("https://discord.gg/xfsFZ8ncz");
        }
        ImGui::SameLine();
        if (ImGui::SmallButton(uiT("Trakteer krixsan (Tip Jar Kreator)###f1_trk", "Support krixsan (Trakteer Tip Jar)###f1_trk")))
        {
            OpenURL("https://trakteer.id/krixsan");
        }
    }

    void drawControlsTab()
    {
        static std::string s_ctrlStatus;
        static int s_captureAction = -1;
        static int s_captureSlot = -1;
        static bool s_captureArmed = false;
        basara::controls::init();
        const auto cfg = basara::controls::snapshot();

        if (s_captureAction >= 0 && s_captureAction < basara::controls::kActionCount)
        {
            if (IsKeyPressed(KEY_ESCAPE))
            {
                s_captureAction = -1;
                s_captureSlot = -1;
                s_captureArmed = false;
            }
            else if (IsKeyPressed(KEY_DELETE))
            {
                basara::controls::setBinding(s_captureAction, s_captureSlot, 0);
                basara::controls::saveControlsIni(&s_ctrlStatus);
                s_captureAction = -1;
                s_captureSlot = -1;
                s_captureArmed = false;
            }
            else if (s_captureSlot == 0 || s_captureSlot == 1)
            {
                if (!s_captureArmed)
                {
                    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT))
                        s_captureArmed = true;
                }
                else
                {
                    int captured = 0;
                    const int key = GetKeyPressed();
                    if (key > 0 && key != KEY_F1 && key != KEY_ESCAPE && key != KEY_DELETE)
                        captured = key;
                    else if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) captured = basara::controls::kMouseLeft;
                    else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) captured = basara::controls::kMouseRight;
                    else if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) captured = basara::controls::kMouseMiddle;
                    else if (IsMouseButtonPressed(MOUSE_BUTTON_SIDE)) captured = basara::controls::kMouseSide1;
                    else if (IsMouseButtonPressed(MOUSE_BUTTON_EXTRA)) captured = basara::controls::kMouseSide2;

                    if (captured != 0)
                    {
                        basara::controls::setBinding(s_captureAction, s_captureSlot, captured);
                        basara::controls::saveControlsIni(&s_ctrlStatus);
                        s_captureAction = -1;
                        s_captureSlot = -1;
                        s_captureArmed = false;
                    }
                }
            }
            else if (s_captureSlot == 2 && IsGamepadAvailable(0))
            {
                for (int gb = 1; gb <= 17; ++gb)
                {
                    if (IsGamepadButtonPressed(0, gb))
                    {
                        basara::controls::setBinding(s_captureAction, 2, gb);
                        basara::controls::saveControlsIni(&s_ctrlStatus);
                        s_captureAction = -1;
                        s_captureSlot = -1;
                        s_captureArmed = false;
                        break;
                    }
                }
            }
        }

        ImGui::SeparatorText(uiT("Kamera Mouse (Kontrol Aksi PC)", "Mouse Look Camera (PC Action Controls)"));
        {
            bool mcam = basara::settings::mouseCamera();
            if (ImGui::Checkbox(uiT("Kamera Mouse###mcam", "Mouse Camera Look###mcam"), &mcam))
            {
                basara::settings::setMouseCamera(mcam);
                basara::settings::saveIniFile();
            }
            ImGui::SameLine();
            float msens = basara::settings::mouseSensitivity();
            ImGui::SetNextItemWidth(150.0f);
            if (ImGui::SliderFloat(uiT("Sensitivitas###msens", "Sensitivity###msens"), &msens, 0.10f, 3.00f, "%.2fx"))
            {
                basara::settings::setMouseSensitivity(msens);
                basara::settings::saveIniFile();
            }
            ImGui::SameLine();
            bool minv = basara::settings::mouseInvertY();
            if (ImGui::Checkbox(uiT("Balik Sumbu Y###minv", "Invert Y###minv"), &minv))
            {
                basara::settings::setMouseInvertY(minv);
                basara::settings::saveIniFile();
            }
            ImGui::SameLine();
            if (ImGui::Button(uiT("Preset: PC (WASD + Mouse)###preset_pc", "Preset: PC (WASD + Mouse)###preset_pc")))
            {
                basara::controls::applyPcMousePreset();
                basara::controls::saveControlsIni(&s_ctrlStatus);
                basara::settings::setMouseCamera(true);
                basara::settings::saveIniFile();
            }
        }

        ImGui::SeparatorText(uiT("Kustomisasi Tombol & Stik (controls.ini)", "Custom Key & Gamepad Bindings (controls.ini)"));
        if (s_captureAction >= 0)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f),
                               uiT("Tekan tombol baru untuk '%s' (Delete = Kosongkan, Esc = Batal)...",
                                   "Press new input for '%s' (Delete = Unbind, Esc = Cancel)..."),
                               basara::controls::kActionMeta[s_captureAction].label);
        }
        else
        {
            ImGui::TextDisabled("%s", uiT("Klik slot mana saja untuk mengubah tombol. Input game otomatis jeda saat menu ini terbuka.",
                                          "Click any slot to rebind. Game input pauses automatically while this menu is open."));
        }

        if (ImGui::BeginTable("controls-bindings", 4, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY, ImVec2(0.0f, 220.0f)))
        {
            ImGui::TableSetupColumn(uiT("Input PS2", "PS2 Input"), ImGuiTableColumnFlags_WidthStretch, 1.8f);
            ImGui::TableSetupColumn(uiT("Tombol 1", "Key 1"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn(uiT("Tombol 2", "Key 2"), ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn(uiT("Stik #1", "Gamepad #1"), ImGuiTableColumnFlags_WidthStretch, 1.1f);
            ImGui::TableHeadersRow();

            for (int i = 0; i < basara::controls::kActionCount; ++i)
            {
                const auto &meta = basara::controls::kActionMeta[i];
                const auto &b = cfg.bindings[i];
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(meta.label);

                auto slotButton = [&](int slot, const std::string &lbl, bool enabled)
                {
                    ImGui::TableNextColumn();
                    if (!enabled)
                    {
                        ImGui::TextDisabled("---");
                        return;
                    }
                    const bool capturing = (s_captureAction == i && s_captureSlot == slot);
                    const std::string btnText = (capturing ? "[...]" : lbl) + "##bind_" + std::to_string(i) + "_" + std::to_string(slot);
                    if (ImGui::Button(btnText.c_str(), ImVec2(-1.0f, 0.0f)))
                    {
                        s_captureAction = i;
                        s_captureSlot = slot;
                        s_captureArmed = false;
                    }
                };

                slotButton(0, basara::controls::keyName(b.keyPrimary), true);
                slotButton(1, basara::controls::keyName(b.keySecondary), meta.isButton);
                slotButton(2, basara::controls::padButtonName(b.padButton), meta.isButton);
            }
            ImGui::EndTable();
        }

        ImGui::SeparatorText(uiT("Aksesibilitas: Tahan Tombol (Turbo)", "Accessibility: Hold Instead of Mashing (Turbo)"));
        bool mashOn = cfg.holdMashEnabled;
        uint16_t mashMask = cfg.holdMashMask;
        int mashHz = cfg.holdMashHz;
        int mashDelay = cfg.holdMashDelayMs;
        bool mashChanged = false;
        if (ImGui::Checkbox(uiT("Aktifkan Tahan-untuk-Spam###mash_en", "Enable Hold-to-Mash###mash_en"), &mashOn))
            mashChanged = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(140.0f);
        if (ImGui::SliderInt(uiT("Kecepatan (Hz)###mash_hz", "Rate (Hz)###mash_hz"), &mashHz, 8, 20, "%d Hz"))
            mashChanged = true;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(140.0f);
        if (ImGui::SliderInt(uiT("Jeda Tahan###mash_ms", "Hold Delay###mash_ms"), &mashDelay, 50, 400, "%d ms"))
            mashChanged = true;

        struct MashBtnChoice { const char *nameId; const char *nameEn; const char *id; uint16_t mask; };
        constexpr MashBtnChoice kMashChoices[8] = {
            {"Kotak", "Square", "###m_sq", 0x8000u},
            {"Segitiga", "Triangle", "###m_tri", 0x1000u},
            {"Lingkaran", "Circle", "###m_cir", 0x2000u},
            {"Silang", "Cross", "###m_x", 0x4000u},
            {"L1", "L1", "###m_l1", 0x0400u},
            {"R1", "R1", "###m_r1", 0x0800u},
            {"L2", "L2", "###m_l2", 0x0100u},
            {"R2", "R2", "###m_r2", 0x0200u}};
        for (int m = 0; m < 8; ++m)
        {
            if (m > 0 && m != 4)
                ImGui::SameLine();
            bool sel = (mashMask & kMashChoices[m].mask) != 0u;
            const std::string lbl = std::string(uiT(kMashChoices[m].nameId, kMashChoices[m].nameEn)) + kMashChoices[m].id;
            if (ImGui::Checkbox(lbl.c_str(), &sel))
            {
                if (sel)
                    mashMask |= kMashChoices[m].mask;
                else
                    mashMask &= ~kMashChoices[m].mask;
                mashChanged = true;
            }
        }
        if (mashChanged)
        {
            basara::controls::setHoldMash(mashOn, mashMask, mashHz, mashDelay);
            basara::controls::saveControlsIni(&s_ctrlStatus);
        }

        ImGui::Separator();
        if (ImGui::Button(uiT("Simpan controls.ini###savectrl", "Save controls.ini###savectrl")))
            basara::controls::saveControlsIni(&s_ctrlStatus);
        ImGui::SameLine();
        if (ImGui::Button(uiT("Muat Ulang controls.ini###loadctrl", "Reload controls.ini###loadctrl")))
            basara::controls::loadControlsIni(&s_ctrlStatus);
        ImGui::SameLine();
        if (ImGui::Button(uiT("Reset Kontrol Bawaan###rstctrl", "Reset Controls Defaults###rstctrl")))
        {
            basara::controls::resetDefaults();
            basara::controls::saveControlsIni(&s_ctrlStatus);
        }
        if (!s_ctrlStatus.empty())
        {
            ImGui::SameLine();
            ImGui::TextUnformatted(s_ctrlStatus.c_str());
        }
    }

    bool writeGuestU8NoThrow(uint8_t *rdram, uint32_t addr, uint8_t val)
    {
        if (uint8_t *ptr = getMemPtr(rdram, addr))
        {
            *ptr = val;
            return true;
        }
        return false;
    }

    bool writeGuestU16NoThrow(uint8_t *rdram, uint32_t addr, uint16_t val)
    {
        if (uint8_t *ptr = getMemPtr(rdram, addr))
        {
            std::memcpy(ptr, &val, sizeof(val));
            return true;
        }
        return false;
    }

    bool writeGuestU32NoThrow(uint8_t *rdram, uint32_t addr, uint32_t val)
    {
        if (uint8_t *ptr = getMemPtr(rdram, addr))
        {
            std::memcpy(ptr, &val, sizeof(val));
            return true;
        }
        return false;
    }

    bool readGuestU16NoThrow(uint8_t *rdram, uint32_t addr, uint16_t &out)
    {
        if (uint8_t *ptr = getMemPtr(rdram, addr))
        {
            std::memcpy(&out, ptr, sizeof(out));
            return true;
        }
        return false;
    }

    struct PnachLine
    {
        uint32_t rawAddr = 0;
        uint32_t val = 0;
    };

    struct PnachGroup
    {
        std::string name;
        std::vector<PnachLine> lines;
        bool enabled = false;
        bool touchesCode = false;
    };

    std::string trimWs(const std::string &s)
    {
        size_t b = 0;
        while (b < s.size() && std::isspace(static_cast<unsigned char>(s[b])))
            ++b;
        size_t e = s.size();
        while (e > b && std::isspace(static_cast<unsigned char>(s[e - 1])))
            --e;
        return s.substr(b, e - b);
    }

    bool isSafeStaticDataAddress(uint32_t rawAddr)
    {
        const uint8_t type = static_cast<uint8_t>((rawAddr >> 28) & 0xFu);
        const uint32_t phys = rawAddr & 0x0FFFFFFFu;
        if (type == 0xDu)
        {
            return phys >= 0x00400000u && phys < 0x02000000u;
        }
        return phys >= 0x00400000u && phys < 0x01000000u;
    }

    bool loadPnachFile(const std::string &path, std::vector<PnachGroup> &groups, std::string &status)
    {
        std::ifstream in(path);
        if (!in.is_open())
        {
            status = "Failed to open: " + path;
            return false;
        }
        groups.clear();
        PnachGroup *cur = nullptr;
        std::string line;
        while (std::getline(in, line))
        {
            const size_t cpos = line.find("//");
            if (cpos != std::string::npos)
                line = line.substr(0, cpos);
            line = trimWs(line);
            if (line.empty())
                continue;
            if (line.front() == '[' && line.back() == ']')
            {
                groups.push_back(PnachGroup{line.substr(1, line.size() - 2), {}, false, false});
                cur = &groups.back();
                continue;
            }
            if (line.rfind("patch=", 0) != 0)
                continue;
            std::stringstream ss(line.substr(6));
            std::string place, cpu, addrStr, mode, valStr;
            if (!std::getline(ss, place, ',') || !std::getline(ss, cpu, ',') ||
                !std::getline(ss, addrStr, ',') || !std::getline(ss, mode, ',') ||
                !std::getline(ss, valStr, ','))
                continue;
            if (trimWs(cpu) != "EE")
                continue;
            uint32_t rawAddr = 0, val = 0;
            try
            {
                rawAddr = static_cast<uint32_t>(std::stoul(trimWs(addrStr), nullptr, 16));
                val = static_cast<uint32_t>(std::stoul(trimWs(valStr), nullptr, 16));
            }
            catch (...)
            {
                continue;
            }
            if (!cur)
            {
                groups.push_back(PnachGroup{"Default", {}, false, false});
                cur = &groups.back();
            }
            if (!isSafeStaticDataAddress(rawAddr))
                cur->touchesCode = true;
            cur->lines.push_back(PnachLine{rawAddr, val});
        }
        status = "Loaded " + std::to_string(groups.size()) + " cheat block(s)";
        return !groups.empty();
    }

    int applyPnachGroup(PS2Runtime *runtime, uint8_t *rdram, const PnachGroup &g, bool allowCodeWrites)
    {
        if (!rdram)
            return 0;
        int written = 0;
        bool touchesCode = false;
        for (size_t i = 0; i < g.lines.size(); ++i)
        {
            const uint32_t raw = g.lines[i].rawAddr;
            const uint32_t val = g.lines[i].val;
            const uint8_t type = static_cast<uint8_t>((raw >> 28) & 0xFu);
            const uint32_t addr = raw & 0x0FFFFFFFu;
            if (type == 0xDu)
            {
                uint16_t curVal = 0;
                const bool okRead = readGuestU16NoThrow(rdram, addr, curVal);
                const uint16_t target = static_cast<uint16_t>(val & 0xFFFFu);
                const uint8_t sub = static_cast<uint8_t>((raw >> 24) & 0xFu);
                const bool cond = okRead && ((sub == 0u || sub == 1u) ? (curVal == target) : (curVal != target));
                if (!cond)
                    ++i; // skip next line when conditional fails
                continue;
            }
            if (type == 0x4u)
            {
                if (i + 1 >= g.lines.size())
                    break;
                const uint32_t count = (val >> 16) & 0xFFFFu;
                const uint32_t step = (val & 0xFFFFu) * 4u;
                const uint32_t fill = g.lines[i + 1].rawAddr;
                const uint32_t inc = g.lines[i + 1].val;
                ++i;
                for (uint32_t k = 0; k < count; ++k)
                {
                    const uint32_t targetAddr = addr + k * step;
                    if (!allowCodeWrites && !isSafeStaticDataAddress(targetAddr))
                        continue;
                    if (writeGuestU32NoThrow(rdram, targetAddr, fill + k * inc))
                    {
                        ++written;
                        if (!isSafeStaticDataAddress(targetAddr))
                            touchesCode = true;
                    }
                }
                continue;
            }
            if (!allowCodeWrites && !isSafeStaticDataAddress(raw))
                continue;
            if (type == 0x0u && writeGuestU8NoThrow(rdram, addr, static_cast<uint8_t>(val & 0xFFu)))
            {
                ++written;
                if (!isSafeStaticDataAddress(raw))
                    touchesCode = true;
            }
            else if (type == 0x1u && writeGuestU16NoThrow(rdram, addr, static_cast<uint16_t>(val & 0xFFFFu)))
            {
                ++written;
                if (!isSafeStaticDataAddress(raw))
                    touchesCode = true;
            }
            else if (type == 0x2u && writeGuestU32NoThrow(rdram, addr, val))
            {
                ++written;
                if (!isSafeStaticDataAddress(raw))
                    touchesCode = true;
            }
        }
        if (touchesCode && written > 0 && runtime)
        {
            ps2SyncSelfModifiedCode(runtime, rdram);
        }
        return written;
    }

    void drawRemasterTab(PS2Runtime &runtime, bool devMode)
    {
        (void)runtime;
        auto &rs = basara::remaster::state();

        const bool isId = (basara::settings::textLanguage() == 1);
        std::lock_guard<std::mutex> lock(rs.mutex);

        ImGui::SeparatorText(uiT("Tantangan & Timer Speedrun", "Challenges & Speedrun Timer"));
        ImGui::Checkbox(uiT("Mode One-Hit (HP pemain terkunci di 1)", "One-Hit Mode (Lock player HP to 1)"), &rs.oneHitMode);
        if (ImGui::Checkbox(uiT("Mode No-Healing (HP tidak bisa pulih)", "No-Healing Mode (Block HP recovery)"), &rs.noHealingMode))
            rs.lastBattleHp = 0;
        ImGui::Checkbox(uiT("Basara / Drive Camera Punch (Dinamis)", "Basara / Drive Camera Punch (Dynamic)"), &rs.cameraPunchEnabled);
        const double sec = rs.timerRunning
            ? rs.elapsedSec + std::chrono::duration<double>(std::chrono::steady_clock::now() - rs.timerStart).count()
            : rs.elapsedSec;
        const int mins = static_cast<int>(sec) / 60;
        const double rem = sec - static_cast<double>(mins * 60);
        ImGui::Text("Timer: %02d:%05.2f  |  %s: %u  |  %s: %u",
                    mins, rem,
                    uiT("Masuk Stage", "Battles"), rs.battlesEntered,
                    uiT("Menang", "Clears"), rs.stageClears);
        if (ImGui::Button(rs.timerRunning ? uiT("Jeda Timer", "Pause Timer") : uiT("Mulai Timer", "Start Timer")))
        {
            if (rs.timerRunning)
            {
                rs.elapsedSec += std::chrono::duration<double>(std::chrono::steady_clock::now() - rs.timerStart).count();
                rs.timerRunning = false;
            }
            else
            {
                rs.timerStart = std::chrono::steady_clock::now();
                rs.timerRunning = true;
            }
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Reset Timer", "Reset Timer")))
        {
            rs.timerRunning = false;
            rs.elapsedSec = 0.0;
        }

        ImGui::Spacing();
        ImGui::SeparatorText(uiT("Pencapaian (HD Collection Style)", "Achievements (HD Collection Style)"));
        int unlockedCount = 0;
        for (const auto &a : rs.achievements)
            if (a.unlocked)
                ++unlockedCount;
        ImGui::Text("%s: %d / %d  (basara2_achievements.json)",
                    uiT("Terbuka", "Unlocked"), unlockedCount, static_cast<int>(rs.achievements.size()));
        for (const auto &a : rs.achievements)
        {
            ImGui::TextColored(
                a.unlocked ? ImVec4(0.45f, 0.95f, 0.55f, 1.0f) : ImVec4(0.65f, 0.65f, 0.68f, 1.0f),
                "[%s] %s — %s",
                a.unlocked ? "OK" : "  ",
                isId ? a.titleId : a.titleEn,
                isId ? a.descId : a.descEn);
        }

        if (devMode)
        {
            ImGui::Spacing();
            ImGui::SeparatorText(uiT("Generator Randomizer Run", "Randomizer Run Generator"));
            static int seedInput = 20261220;
            ImGui::InputInt(uiT("Seed", "Seed"), &seedInput);
            ImGui::SameLine();
            if (ImGui::Button(uiT("Acak Run", "Roll Run")))
            {
                uint32_t x = static_cast<uint32_t>(seedInput ? seedInput : 1);
                x ^= x << 13; x ^= x >> 17; x ^= x << 5;
                rs.randomizerSeed = static_cast<uint32_t>(seedInput);
                rs.pickedCharIdx = static_cast<int>(x % (sizeof(basara::remaster::kPlayableRoster) / sizeof(basara::remaster::kPlayableRoster[0])));
                x ^= x << 13; x ^= x >> 17; x ^= x << 5;
                rs.pickedStageIdx = static_cast<int>((x % 64u) + 1u);
            }
            ImGui::Text("%s: %s  |  Stage #%d / 64",
                        uiT("Karakter", "Character"),
                        basara::remaster::kPlayableRoster[rs.pickedCharIdx],
                        rs.pickedStageIdx);
            ImGui::Checkbox(uiT("Randomizer Modifier Dalam Stage", "Real In-Stage Randomizer Modifier"), &rs.inStageRandomizer);
            if (rs.inStageRandomizer && !rs.activeRandomizerMod.empty())
                ImGui::TextColored(ImVec4(0.95f, 0.80f, 0.35f, 1.0f), "%s: %s",
                                   uiT("Modifier Aktif", "Active Stage Modifier"), rs.activeRandomizerMod.c_str());

            ImGui::Spacing();
            ImGui::SeparatorText(uiT("Balance Mod Loader (mods/*/balance.ini)", "Balance Mod Loader (mods/*/balance.ini)"));
            if (!rs.balanceModsScanned)
                basara::remaster::scanBalanceModsLocked(rs);
            if (ImGui::Button(uiT("Pindai Balance", "Rescan Balance")))
                basara::remaster::scanBalanceModsLocked(rs);
            ImGui::SameLine();
            if (ImGui::Button(uiT("Reset Balance", "Reset Balance")))
                basara::remaster::resetBalanceModLocked(rs);
            ImGui::SameLine();
            ImGui::Text("%s: %zu", uiT("Ditemukan", "Found"), rs.balanceMods.size());
            for (int bi = 0; bi < static_cast<int>(rs.balanceMods.size()); ++bi)
            {
                const auto &bm = rs.balanceMods[bi];
                const bool isActive = (rs.activeBalanceModIdx == bi);
                ImGui::PushID(2000 + bi);
                if (isActive)
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55f, 0.35f, 0.18f, 1.0f));
                if (ImGui::SmallButton(bm.displayName.c_str()))
                {
                    if (basara::remaster::applyBalanceModFileLocked(rs, bm.iniPath))
                        rs.activeBalanceModIdx = bi;
                }
                if (isActive)
                    ImGui::PopStyleColor();
                if ((bi % 3) != 2 && bi + 1 < static_cast<int>(rs.balanceMods.size()))
                    ImGui::SameLine();
                ImGui::PopID();
            }
            if (rs.balance.active)
            {
                ImGui::TextDisabled("DMG x%.2f | Basara x%.2f | +%.0f/s | HP +%.0f/s | Orbs %d",
                                    rs.balance.damageTakenMult, rs.balance.basaraGainMult,
                                    rs.balance.basaraRegenPerSec, rs.balance.hpRegenPerSec,
                                    rs.balance.driveOrbStart);
            }
            if (!rs.lastBalanceMsg.empty())
                ImGui::TextDisabled("%s", rs.lastBalanceMsg.c_str());
        }

        ImGui::Spacing();
        ImGui::SeparatorText(uiT("Mode Foto (Kamera Bebas Battle)", "Photo Mode (Battle Free Camera)"));
        if (ImGui::Checkbox(uiT("Aktifkan Mode Foto", "Enable Photo Mode"), &rs.photoMode))
        {
            rs.photoCapturedBase = false;
            if (!rs.photoMode)
                rs.photoOffX = rs.photoOffY = rs.photoOffZ = 0.0f;
        }
        if (rs.photoMode)
        {
            ImGui::SliderFloat(uiT("Geser X", "Offset X"), &rs.photoOffX, -200.0f, 200.0f, "%.1f");
            ImGui::SliderFloat(uiT("Geser Y (Tinggi)", "Offset Y (Height)"), &rs.photoOffY, -100.0f, 200.0f, "%.1f");
            ImGui::SliderFloat(uiT("Geser Z (Jarak)", "Offset Z (Distance)"), &rs.photoOffZ, -200.0f, 200.0f, "%.1f");
            if (ImGui::Button(uiT("Reset Kamera", "Reset Camera")))
            {
                rs.photoOffX = rs.photoOffY = rs.photoOffZ = 0.0f;
                rs.photoCapturedBase = false;
            }
        }

        ImGui::Spacing();
        ImGui::SeparatorText(uiT("Soundtrack Kustom (mods/custom_music/)", "Custom Soundtrack (mods/custom_music/)"));
        ImGui::Checkbox(uiT("Auto-Match BGM per Stage (stage_<id>.mp3)", "Auto-Match Stage BGM (stage_<id>.mp3)"), &rs.autoStageMusic);
        if (!rs.musicScanned)
            basara::remaster::scanCustomMusicLocked(rs);
        if (ImGui::Button(uiT("Pindai Ulang Lagu", "Rescan Tracks")))
            basara::remaster::scanCustomMusicLocked(rs);
        ImGui::SameLine();
        ImGui::Text("%s: %zu", uiT("Ditemukan", "Found"), rs.customTracks.size());
        if (rs.customTrackPlaying && !rs.currentTrackName.empty())
            ImGui::TextDisabled("%s: %s", uiT("Sedang diputar", "Playing"), rs.currentTrackName.c_str());
        for (int ti = 0; ti < static_cast<int>(rs.customTracks.size()); ++ti)
        {
            const auto &tr = rs.customTracks[ti];
            ImGui::BulletText("%s", tr.c_str());
            ImGui::SameLine();
            ImGui::PushID(ti);
            if (ImGui::SmallButton(uiT("Putar", "Play")))
                basara::remaster::playCustomTrackLocked(rs, ti);
            ImGui::PopID();
        }
        if (rs.customTrackPlaying)
        {
            if (ImGui::Button(uiT("Hentikan Musik Kustom", "Stop Custom Track")))
                basara::remaster::stopCustomTrackLocked(rs);
        }

        ImGui::Spacing();
        ImGui::SeparatorText(uiT("Watchdog & Laporan Sesi (R3/R5)", "Watchdog & Session Report (R3/R5)"));
        ImGui::Text("%s: %.1f ms  |  %s: %u",
                    uiT("Jeda tick maksimum", "Max tick gap"), rs.maxTickGapMs,
                    uiT("Stall (>=3s)", "Stalls (>=3s)"), rs.stallCount);
        if (ImGui::Button(uiT("Reset Watchdog", "Reset Watchdog")))
        {
            rs.maxTickGapMs = 0.0;
            rs.stallCount = 0u;
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Ekspor Statistik JSON", "Export Stats JSON")))
            basara::remaster::exportSessionReportLocked(rs);
        if (!rs.lastExportMsg.empty())
            ImGui::TextDisabled("%s", rs.lastExportMsg.c_str());

        if (devMode)
        {
            ImGui::Spacing();
            ImGui::SeparatorText(uiT("Aksesibilitas & QoL (R1)", "Accessibility & QoL (R1)"));
            const char *promptItems[] = {"Auto", "PlayStation", "Xbox", "Switch", "Keyboard"};
            ImGui::Combo(uiT("Ikon Tombol", "Button Prompts"), &rs.promptStyle, promptItems, 5);
            const char *activePrompt = (rs.promptStyle == 0)
                ? (IsGamepadAvailable(0) ? "Xbox (Auto)" : "Keyboard (Auto)")
                : promptItems[rs.promptStyle];
            ImGui::SameLine();
            ImGui::TextDisabled("-> %s", activePrompt);
            const char *cbItems[] = {"Off", "Protanopia", "Deuteranopia", "Tritanopia"};
            if (ImGui::Combo(uiT("Mode Buta Warna", "Colorblind Mode"), &rs.colorblindMode, cbItems, 4))
                basara::remaster::setR1ColorblindMode(rs.colorblindMode);
            const char *autoItems[] = {"Off", "60s", "180s", "300s"};
            ImGui::Combo(uiT("Interval Autosave", "Autosave Interval"), &rs.autosaveInterval, autoItems, 4);

            ImGui::Spacing();
            ImGui::SeparatorText(uiT("Boss Rush & Mod Manager (R4)", "Boss Rush & Mod Manager (R4)"));
            ImGui::Checkbox(uiT("Aktifkan Boss Rush Tracker", "Enable Boss Rush Tracker"), &rs.bossRushActive);
            ImGui::SameLine();
            ImGui::Text("%s: %u", uiT("Clear", "Clears"), rs.bossRushClears);
            if (ImGui::Button(uiT("Reset Boss Rush", "Reset Boss Rush")))
                rs.bossRushClears = 0u;
            if (!rs.modsScanned)
                basara::remaster::scanModPacksLocked(rs);
            ImGui::SameLine();
            if (ImGui::Button(uiT("Pindai Mod", "Rescan Mods")))
                basara::remaster::scanModPacksLocked(rs);
            ImGui::Text("%s: %zu", uiT("Folder Mod", "Mod Folders"), rs.modPacks.size());
            for (const auto &mp : rs.modPacks)
                ImGui::BulletText("%s", mp.c_str());
        }

        ImGui::Spacing();
        ImGui::SeparatorText(uiT("Visual Generasi Baru (V1 Stylized)", "Next-Gen Stylized Visuals (V1)"));
        int sunLv = basara::remaster::v1SunShafts();
        const char *sunItems[] = {"Off", "Low", "High"};
        if (ImGui::Combo(uiT("Sun Shafts / Sky Glow", "Sun Shafts / Sky Glow"), &sunLv, sunItems, 3))
            basara::remaster::setV1SunShafts(sunLv);
        bool animeEdge = basara::remaster::v1AnimeEdge();
        if (ImGui::Checkbox(uiT("Anime Ink Edge (Siluet Karakter)", "Anime Ink Edge (Character Silhouette)"), &animeEdge))
            basara::remaster::setV1AnimeEdge(animeEdge);
        bool cinemaGrade = basara::remaster::v1CinemaGrade();
        if (ImGui::Checkbox(uiT("Color Grading & Vignette Sinematik", "Cinematic Color Grading & Vignette"), &cinemaGrade))
            basara::remaster::setV1CinemaGrade(cinemaGrade);
        bool photoDof = basara::remaster::v1PhotoDof();
        if (ImGui::Checkbox(uiT("Depth of Field (Blur Latar Photo Mode)", "Depth of Field (Background Blur)"), &photoDof))
            basara::remaster::setV1PhotoDof(photoDof);
        if (!rs.shaderPresetsScanned)
            basara::remaster::scanShaderPresetsLocked(rs);
        if (ImGui::Button(uiT("Pindai Ulang Preset", "Rescan Presets")))
            basara::remaster::scanShaderPresetsLocked(rs);
        ImGui::SameLine();
        if (ImGui::Button(uiT("Reset Visual", "Reset Visuals")))
            basara::remaster::resetVisualPresetLocked(rs);
        ImGui::SameLine();
        ImGui::Text("%s: %zu", uiT("Ditemukan", "Found"), rs.shaderPresets.size());
        for (int pi = 0; pi < static_cast<int>(rs.shaderPresets.size()); ++pi)
        {
            const auto &preset = rs.shaderPresets[pi];
            const bool isActive = (rs.activeShaderPresetIdx == pi);
            ImGui::PushID(1000 + pi);
            if (isActive)
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.20f, 0.55f, 0.35f, 1.0f));
            if (ImGui::SmallButton(preset.displayName.c_str()))
            {
                if (basara::remaster::applyShaderPresetFileLocked(rs, preset.iniPath))
                    rs.activeShaderPresetIdx = pi;
            }
            if (isActive)
                ImGui::PopStyleColor();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", preset.packName.c_str());
            if ((pi % 3) != 2 && pi + 1 < static_cast<int>(rs.shaderPresets.size()))
                ImGui::SameLine();
            ImGui::PopID();
        }
        if (!rs.lastPresetMsg.empty())
            ImGui::TextDisabled("%s", rs.lastPresetMsg.c_str());

        if (devMode)
        {
            ImGui::Spacing();
            ImGui::SeparatorText(uiT("R5 Eksperimental (R&D Flags)", "R5 Experimental (R&D Flags)"));
            const char *hzItems[] = {"60 Hz", "120 Hz (R&D)", "240 Hz (R&D)"};
            int hzIdx = (rs.smoothMotionHz == 240) ? 2 : (rs.smoothMotionHz == 120 ? 1 : 0);
            if (ImGui::Combo(uiT("Target Smooth Motion", "Smooth Motion Target"), &hzIdx, hzItems, 3))
            {
                rs.smoothMotionHz = (hzIdx == 2) ? 240 : (hzIdx == 1 ? 120 : 60);
                basara::remaster::setR5SmoothMotionHz(rs.smoothMotionHz);
            }
            const char *audItems[] = {"Stereo", "5.1 (R&D)", "7.1 (R&D)"};
            if (ImGui::Combo(uiT("Channel Audio", "Audio Channels"), &rs.audioChannels, audItems, 3))
                basara::remaster::setR5AudioChannels(rs.audioChannels);
            if (ImGui::Checkbox(uiT("Replay Ring-Buffer (R&D)", "Replay Ring-Buffer (R&D)"), &rs.replayBufferEnabled))
                basara::remaster::setR5ReplayBuffer(rs.replayBufferEnabled);
            ImGui::SameLine();
            if (ImGui::SmallButton(uiT("Ekspor Klip (.mp4)", "Export Replay Clip (.mp4)")))
                basara::replay::exportClipAsync();
            ImGui::TextDisabled("%s: %zu / %zu | %s",
                                uiT("Frame buffer", "Buffered frames"),
                                basara::replay::bufferedFrames(),
                                basara::replay::kMaxFrames,
                                basara::replay::lastStatus().c_str());
            if (ImGui::Checkbox(uiT("Level B True Lighting Proto (R&D)", "Level B True Lighting Proto (R&D)"), &rs.levelBLightingProto))
                basara::remaster::setR5LevelBLighting(rs.levelBLightingProto);
            bool taaProto = basara::remaster::r5TemporalAA();
            if (ImGui::Checkbox(uiT("Temporal AA / Upscale Proto (R&D)", "Temporal AA / Upscale Proto (R&D)"), &taaProto))
                basara::remaster::setR5TemporalAA(taaProto);
            ImGui::TextDisabled("Upscaler Probe: %s", basara::dlss::statusText());
            const char *bossItems[] = {
                "Off", "Honganji Kennyo (29)", "Imagawa Yoshimoto (20)", "Hojo Ujimasa (16)",
                "Miyamoto Musashi (25)", "Fuma Kotaro (30)", "Matsunaga Hisahide (31)", "Generic Busho (21)"
            };
            const int bossIds[] = {-1, 29, 20, 16, 25, 30, 31, 21};
            int bossIdx = 0;
            for (int k = 0; k < 8; ++k)
                if (rs.bossOverrideCharId == bossIds[k]) bossIdx = k;
            if (ImGui::Combo(uiT("Boss/NPC Unlocker (Eksperimen)", "Playable NPC / Boss Unlocker (Experimental)"), &bossIdx, bossItems, 8))
                rs.bossOverrideCharId = bossIds[bossIdx];
        }

        ImGui::Spacing();
        ImGui::SeparatorText(uiT("Sengoku Codex (Ringkasan Sejarah)", "Sengoku Codex (Historical Notes)"));
        for (const auto &entry : basara::remaster::kCodex)
        {
            if (ImGui::TreeNode(entry.name, "%s (%s)", entry.name, entry.clan))
            {
                ImGui::TextWrapped("%s", isId ? entry.summaryId : entry.summaryEn);
                ImGui::TreePop();
            }
        }
    }

    void drawCheatsTab(PS2Runtime &runtime)
    {
        uint8_t *rdram = runtime.memory().getRDRAM();
        static std::string s_status;
        static char s_pnachPath[512] = "";
        static bool s_pathInit = false;
        static std::vector<PnachGroup> s_groups;
        static bool s_keepActive = false;
        static bool s_allowCodeWrites = false;
        if (!s_pathInit)
        {
            s_pathInit = true;
            const char *candidates[] = {
                "cheats/CA857E71 - Sengoku Basara 2 - Eiyuu Gaiden SLPM-66848.pnach",
                "D:\\PCSX2\\cheats\\CA857E71 - Sengoku Basara 2 - Eiyuu Gaiden SLPM-66848.pnach"};
            const char *chosen = candidates[1];
            std::error_code ec;
            for (const char *c : candidates)
            {
                if (std::filesystem::exists(c, ec))
                {
                    chosen = c;
                    break;
                }
            }
            std::snprintf(s_pnachPath, sizeof(s_pnachPath), "%s", chosen);
        }

        ImGui::SeparatorText(uiT("Kotak Latihan Tempur / Sandbox (Opsional)", "Combat Sandbox / Practice Modifiers (Opt-in)"));
        {
            bool sbOn = basara::sandbox::enabled();
            if (ImGui::Checkbox(uiT("Aktifkan Sandbox Tempur###sb_en", "Enable Combat Sandbox###sb_en"), &sbOn)) basara::sandbox::setEnabled(sbOn);
            ImGui::SameLine();
            bool sbHud = basara::sandbox::showHud();
            if (ImGui::Checkbox(uiT("Tampilkan HUD Telemetri###sb_hud", "Show Telemetry Pill###sb_hud"), &sbHud)) basara::sandbox::setShowHud(sbHud);
            ImGui::BeginDisabled(!sbOn);
            bool infHp = basara::sandbox::infiniteHp();
            if (ImGui::Checkbox(uiT("HP Tak Terbatas###sb_hp", "Infinite HP###sb_hp"), &infHp)) basara::sandbox::setInfiniteHp(infHp);
            ImGui::SameLine();
            bool fullBas = basara::sandbox::fullBasara();
            if (ImGui::Checkbox(uiT("Gauge Basara Penuh###sb_bas", "Full Basara Gauge###sb_bas"), &fullBas)) basara::sandbox::setFullBasara(fullBas);
            ImGui::SameLine();
            bool infDrv = basara::sandbox::infiniteDrive();
            if (ImGui::Checkbox(uiT("Sengoku Drive Tanpa Habis###sb_drv", "Infinite Sengoku Drive###sb_drv"), &infDrv)) basara::sandbox::setInfiniteDrive(infDrv);
            ImGui::EndDisabled();
        }

        ImGui::SeparatorText(uiT("Buka Cepat QA SLPM-66848 (RAM Data Aman)", "SLPM-66848 Quick QA Unlocks (Safe Static Data RAM)"));
        ImGui::BeginDisabled(!rdram);
        if (ImGui::Button(uiT("Buka Semua Stage Free Battle & Turnamen###qa_st", "Unlock Free Battle Stages + Tournament###qa_st")))
        {
            writeGuestU8NoThrow(rdram, 0x0051A62Au, 1u);
            writeGuestU32NoThrow(rdram, 0x0051A630u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A634u, 0xFFFFFFFFu);
            s_status = uiT("Diterapkan: Semua stage Free Battle & Turnamen terbuka",
                           "Applied: Free Battle Stages + Tournament unlocked");
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Buka Gelar / Musik / Video###qa_gal", "Unlock Titles / Music / Movies###qa_gal")))
        {
            writeGuestU32NoThrow(rdram, 0x0051A6E0u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A6E4u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A6E8u, 0x001FFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A718u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A71Cu, 0x0003FFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A720u, 0x003FFFFFu);
            s_status = uiT("Diterapkan: Gelar, Musik, & Video terbuka",
                           "Applied: Titles, Music, Movies unlocked");
        }
        if (ImGui::Button(uiT("Uang Maksimal (9.999.999)###qa_mon", "Max Money (9,999,999)###qa_mon")))
        {
            writeGuestU32NoThrow(rdram, 0x0051A500u, 0x0098967Fu);
            s_status = uiT("Diterapkan: Uang = 9.999.999", "Applied: Money = 9,999,999");
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Buka Semua Item###qa_itm", "Unlock All Items###qa_itm")))
        {
            for (uint32_t i = 0; i < 0x2Du; ++i)
                writeGuestU32NoThrow(rdram, 0x0051A520u + i * 4u, 0xE4E4E4E4u);
            s_status = uiT("Diterapkan: Seluruh 45 slot item terbuka", "Applied: All 45 item slots filled");
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Buka Semua (RAM Data Aman)###qa_all", "Unlock Everything (Safe Static RAM)###qa_all")))
        {
            writeGuestU32NoThrow(rdram, 0x0051A500u, 0x0098967Fu);
            for (uint32_t i = 0; i < 0x2Du; ++i)
                writeGuestU32NoThrow(rdram, 0x0051A520u + i * 4u, 0xE4E4E4E4u);
            writeGuestU8NoThrow(rdram, 0x0051A62Au, 1u);
            writeGuestU32NoThrow(rdram, 0x0051A630u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A634u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A6E0u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A6E4u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A6E8u, 0x001FFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A718u, 0xFFFFFFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A71Cu, 0x0003FFFFu);
            writeGuestU32NoThrow(rdram, 0x0051A720u, 0x003FFFFFu);
            s_status = uiT("Diterapkan: Semua buka cepat RAM statis", "Applied all safe static RAM unlocks");
        }

        ImGui::SeparatorText(uiT("Pemuat Cheat .pnach (PCSX2)", "PCSX2 .pnach Loader"));
        ImGui::InputText(uiT("File .pnach###pn_path", ".pnach File###pn_path"), s_pnachPath, sizeof(s_pnachPath));
        if (ImGui::Button(uiT("Muat .pnach###pn_load", "Load .pnach###pn_load")))
        {
            loadPnachFile(s_pnachPath, s_groups, s_status);
        }
        ImGui::SameLine();
        if (ImGui::Button(uiT("Terapkan Terpilih###pn_app", "Apply Checked Once###pn_app")))
        {
            int total = 0;
            for (const PnachGroup &g : s_groups)
                if (g.enabled)
                    total += applyPnachGroup(&runtime, rdram, g, s_allowCodeWrites);
            s_status = uiT("Menerapkan ", "Applied ") + std::to_string(total) + uiT(" penulisan memori", " write(s)");
        }
        ImGui::SameLine();
        ImGui::Checkbox(uiT("Aktif Setiap Frame###pn_keep", "Keep Active Each Frame###pn_keep"), &s_keepActive);
        ImGui::Checkbox(uiT("Izinkan Tulis Kode/Overlay (Sinkron SMC/Interpreter)###pn_code",
                            "Allow Code/Overlay Writes (Syncs SMC/Interpreter)###pn_code"), &s_allowCodeWrites);

        if (s_keepActive)
        {
            for (const PnachGroup &g : s_groups)
                if (g.enabled)
                    applyPnachGroup(&runtime, rdram, g, s_allowCodeWrites);
        }

        if (ImGui::BeginChild("pnach-list", ImVec2(0.0f, 150.0f), true))
        {
            for (size_t i = 0; i < s_groups.size(); ++i)
            {
                ImGui::PushID(static_cast<int>(i));
                ImGui::Checkbox("##en", &s_groups[i].enabled);
                ImGui::SameLine();
                if (s_groups[i].touchesCode)
                    ImGui::Text("[code] %s (%zu lines)", s_groups[i].name.c_str(), s_groups[i].lines.size());
                else
                    ImGui::Text("[data] %s (%zu lines)", s_groups[i].name.c_str(), s_groups[i].lines.size());
                ImGui::PopID();
            }
        }
        ImGui::EndChild();
        ImGui::EndDisabled();

        if (!s_status.empty())
            ImGui::TextUnformatted(s_status.c_str());
    }

    namespace ui_theme
    {
        constexpr ImVec4 OBSIDIAN{0x0D / 255.f, 0x10 / 255.f, 0x17 / 255.f, 0.96f};
        constexpr ImVec4 CARD_BG{0x14 / 255.f, 0x18 / 255.f, 0x22 / 255.f, 0.96f};
        constexpr ImVec4 SURFACE{0x1B / 255.f, 0x20 / 255.f, 0x2D / 255.f, 1.00f};
        constexpr ImVec4 SURFACE_HOVER{0x25 / 255.f, 0x2C / 255.f, 0x3D / 255.f, 1.00f};
        constexpr ImVec4 SURFACE_ACTIVE{0x2E / 255.f, 0x37 / 255.f, 0x4C / 255.f, 1.00f};
        constexpr ImVec4 HAIRLINE{1.00f, 1.00f, 1.00f, 0.10f};
        constexpr ImVec4 IVORY{0xF4 / 255.f, 0xF1 / 255.f, 0xEA / 255.f, 1.00f};
        constexpr ImVec4 MUTED{0x9A / 255.f, 0x96 / 255.f, 0x8E / 255.f, 1.00f};
        constexpr ImVec4 KINTSUGI_GOLD{0xD9 / 255.f, 0xAE / 255.f, 0x57 / 255.f, 1.00f};
        constexpr ImVec4 KINTSUGI_GOLD_BRIGHT{0xEE / 255.f, 0xC6 / 255.f, 0x6F / 255.f, 1.00f};
        constexpr ImVec4 KINTSUGI_GOLD_DIM{0xD9 / 255.f, 0xAE / 255.f, 0x57 / 255.f, 0.22f};
        constexpr ImVec4 CRIMSON{0xC6 / 255.f, 0x22 / 255.f, 0x29 / 255.f, 1.00f};
        constexpr ImVec4 CRIMSON_HOVER{0xE0 / 255.f, 0x30 / 255.f, 0x38 / 255.f, 1.00f};
        constexpr ImVec4 CRIMSON_DOWN{0x9D / 255.f, 0x18 / 255.f, 0x1E / 255.f, 1.00f};
        constexpr ImVec4 EMERALD{0x47 / 255.f, 0xC9 / 255.f, 0x7A / 255.f, 1.00f};
        constexpr ImVec4 EMERALD_BG{0x47 / 255.f, 0xC9 / 255.f, 0x7A / 255.f, 0.16f};
        constexpr ImVec4 MUTED_BG{0x9A / 255.f, 0x96 / 255.f, 0x8E / 255.f, 0.16f};
    } // namespace ui_theme

    void applyBasaraF1Theme()
    {
        ImGuiStyle &s = ImGui::GetStyle();
        s.WindowPadding = ImVec2(14.0f, 12.0f);
        s.FramePadding = ImVec2(10.0f, 6.0f);
        s.CellPadding = ImVec2(8.0f, 5.0f);
        s.ItemSpacing = ImVec2(10.0f, 8.0f);
        s.ItemInnerSpacing = ImVec2(6.0f, 6.0f);
        s.ScrollbarSize = 12.0f;
        s.GrabMinSize = 10.0f;

        s.WindowRounding = 8.0f;
        s.ChildRounding = 6.0f;
        s.FrameRounding = 5.0f;
        s.PopupRounding = 6.0f;
        s.ScrollbarRounding = 6.0f;
        s.GrabRounding = 4.0f;
        s.TabRounding = 5.0f;

        s.WindowBorderSize = 1.0f;
        s.ChildBorderSize = 1.0f;
        s.PopupBorderSize = 1.0f;
        s.FrameBorderSize = 1.0f;
        s.TabBarBorderSize = 1.0f;
        s.SeparatorTextBorderSize = 2.0f;
        s.SeparatorTextPadding = ImVec2(14.0f, 4.0f);

        ImVec4 *c = s.Colors;
        c[ImGuiCol_Text] = ui_theme::IVORY;
        c[ImGuiCol_TextDisabled] = ui_theme::MUTED;
        c[ImGuiCol_WindowBg] = ui_theme::OBSIDIAN;
        c[ImGuiCol_ChildBg] = ui_theme::CARD_BG;
        c[ImGuiCol_PopupBg] = ImVec4(0x11 / 255.f, 0x15 / 255.f, 0x1F / 255.f, 0.98f);
        c[ImGuiCol_Border] = ui_theme::HAIRLINE;
        c[ImGuiCol_BorderShadow] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

        c[ImGuiCol_FrameBg] = ui_theme::SURFACE;
        c[ImGuiCol_FrameBgHovered] = ui_theme::SURFACE_HOVER;
        c[ImGuiCol_FrameBgActive] = ui_theme::SURFACE_ACTIVE;

        c[ImGuiCol_TitleBg] = ImVec4(0x0A / 255.f, 0x0C / 255.f, 0x12 / 255.f, 1.0f);
        c[ImGuiCol_TitleBgActive] = ImVec4(0x12 / 255.f, 0x16 / 255.f, 0x20 / 255.f, 1.0f);
        c[ImGuiCol_TitleBgCollapsed] = ImVec4(0x0A / 255.f, 0x0C / 255.f, 0x12 / 255.f, 0.85f);
        c[ImGuiCol_MenuBarBg] = ImVec4(0x11 / 255.f, 0x14 / 255.f, 0x1E / 255.f, 1.0f);

        c[ImGuiCol_ScrollbarBg] = ImVec4(0x0B / 255.f, 0x0D / 255.f, 0x13 / 255.f, 0.65f);
        c[ImGuiCol_ScrollbarGrab] = ui_theme::SURFACE_HOVER;
        c[ImGuiCol_ScrollbarGrabHovered] = ui_theme::KINTSUGI_GOLD;
        c[ImGuiCol_ScrollbarGrabActive] = ui_theme::KINTSUGI_GOLD_BRIGHT;

        c[ImGuiCol_CheckMark] = ui_theme::KINTSUGI_GOLD_BRIGHT;
        c[ImGuiCol_SliderGrab] = ui_theme::KINTSUGI_GOLD;
        c[ImGuiCol_SliderGrabActive] = ui_theme::KINTSUGI_GOLD_BRIGHT;

        c[ImGuiCol_Button] = ui_theme::SURFACE;
        c[ImGuiCol_ButtonHovered] = ui_theme::SURFACE_HOVER;
        c[ImGuiCol_ButtonActive] = ui_theme::SURFACE_ACTIVE;

        c[ImGuiCol_Header] = ImVec4(0x23 / 255.f, 0x29 / 255.f, 0x39 / 255.f, 0.85f);
        c[ImGuiCol_HeaderHovered] = ImVec4(0xC6 / 255.f, 0x22 / 255.f, 0x29 / 255.f, 0.55f);
        c[ImGuiCol_HeaderActive] = ui_theme::CRIMSON;

        c[ImGuiCol_Separator] = ImVec4(0xD9 / 255.f, 0xAE / 255.f, 0x57 / 255.f, 0.35f);
        c[ImGuiCol_SeparatorHovered] = ui_theme::KINTSUGI_GOLD;
        c[ImGuiCol_SeparatorActive] = ui_theme::KINTSUGI_GOLD_BRIGHT;

        c[ImGuiCol_ResizeGrip] = ui_theme::KINTSUGI_GOLD_DIM;
        c[ImGuiCol_ResizeGripHovered] = ui_theme::KINTSUGI_GOLD;
        c[ImGuiCol_ResizeGripActive] = ui_theme::KINTSUGI_GOLD_BRIGHT;

        c[ImGuiCol_Tab] = ui_theme::SURFACE;
        c[ImGuiCol_TabHovered] = ui_theme::CRIMSON_HOVER;
        c[ImGuiCol_TabActive] = ui_theme::CRIMSON;
        c[ImGuiCol_TabUnfocused] = ImVec4(0x15 / 255.f, 0x19 / 255.f, 0x24 / 255.f, 1.0f);
        c[ImGuiCol_TabUnfocusedActive] = ImVec4(0x88 / 255.f, 0x1B / 255.f, 0x21 / 255.f, 1.0f);

        c[ImGuiCol_TableHeaderBg] = ImVec4(0x18 / 255.f, 0x1D / 255.f, 0x2A / 255.f, 1.0f);
        c[ImGuiCol_TableBorderStrong] = ui_theme::HAIRLINE;
        c[ImGuiCol_TableBorderLight] = ImVec4(1.0f, 1.0f, 1.0f, 0.05f);
        c[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        c[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
        c[ImGuiCol_TextSelectedBg] = ImVec4(0xD9 / 255.f, 0xAE / 255.f, 0x57 / 255.f, 0.30f);
    }

    void drawStatusPill(const char *label, const ImVec4 &bg_col, const ImVec4 &fg_col)
    {
        const ImVec2 text_sz = ImGui::CalcTextSize(label);
        const ImVec2 pad(8.0f, 2.0f);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 size(text_sz.x + pad.x * 2.0f, text_sz.y + pad.y * 2.0f);

        ImGui::Dummy(size);
        ImDrawList *dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                          ImGui::ColorConvertFloat4ToU32(bg_col), 4.0f);
        dl->AddRect(pos, ImVec2(pos.x + size.x, pos.y + size.y),
                    ImGui::ColorConvertFloat4ToU32(ImVec4(fg_col.x, fg_col.y, fg_col.z, 0.45f)), 4.0f);
        dl->AddText(ImVec2(pos.x + pad.x, pos.y + pad.y),
                    ImGui::ColorConvertFloat4ToU32(fg_col), label);
    }

    void drawCardTitle(const char *title)
    {
        ImGui::TextColored(ui_theme::KINTSUGI_GOLD_BRIGHT, "%s", title);
        ImGui::Separator();
        ImGui::Spacing();
    }

    void drawMutedNote(const char *text)
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ui_theme::MUTED);
        ImGui::TextWrapped("%s", text);
        ImGui::PopStyleColor();
    }

    bool drawPrimaryButton(const char *label, const ImVec2 &size = ImVec2(0.0f, 0.0f))
    {
        ImGui::PushStyleColor(ImGuiCol_Button, ui_theme::CRIMSON);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui_theme::CRIMSON_HOVER);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui_theme::CRIMSON_DOWN);
        const bool clicked = ImGui::Button(label, size);
        ImGui::PopStyleColor(3);
        return clicked;
    }

    void drawBossModeTab(PS2Runtime &runtime, bool devMode)
    {
        uint8_t *rdram = runtime.memory().getRDRAM();
        static std::string s_bossStatus;

        basara::boss_mod::Boss_Mod_Config cfg = basara::boss_mod::get_config();
        const basara::boss_mod::Boss_Mod_Telemetry tel = basara::boss_mod::get_telemetry();
        const bool prev_unlock_all = cfg.unlock_all_enabled;
        bool changed = false;

        // Top live status banner.
        if (ImGui::BeginChild("boss-banner", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            ImGui::TextColored(ui_theme::KINTSUGI_GOLD_BRIGHT, "%s",
                               uiT("BOSS MODE — SENGOKU BASARA 2: HEROES", "BOSS MODE — SENGOKU BASARA 2: HEROES"));
            ImGui::SameLine();
            const bool any_active = basara::boss_mod::is_boss_mod_active();
            char pillBuf[64] = {};
            if (any_active)
            {
                std::snprintf(pillBuf, sizeof(pillBuf), "%s  \xC2\xB7  %s",
                              uiT("AKTIF", "ACTIVE"),
                              basara::boss_mod::get_difficulty_name(cfg.boss_difficulty));
            }
            else
            {
                std::snprintf(pillBuf, sizeof(pillBuf), "%s", uiT("NONAKTIF", "OFF"));
            }
            drawStatusPill(pillBuf,
                           any_active ? ui_theme::EMERALD_BG : ui_theme::MUTED_BG,
                           any_active ? ui_theme::EMERALD : ui_theme::MUTED);

            ImGui::Spacing();
            if (devMode)
            {
                ImGui::TextColored(ui_theme::MUTED,
                                   "Hooks: %u/21   |   Boss Voices: %u   |   Boss Anims: %u   |   Charges: %u   |   Drive +1: %u   |   Unlocks: %u",
                                   tel.hooked_count,
                                   tel.boss_voices_loaded_count,
                                   tel.boss_mot_loaded_count,
                                   tel.boss_charges_count,
                                   tel.drive_grants_count,
                                   tel.unlock_all_applied_count);
            }
            else
            {
                drawMutedNote(uiT("Bermain seperti boss musuh — pilih tingkat kesulitan di bawah atau atur opsi secara langsung.",
                                  "Play like an enemy warlord boss — choose your difficulty below or customize options live."));
            }
        }
        ImGui::EndChild();

        ImGui::Spacing();

        // Card 1: Boss Mode Difficulty Tiers.
        if (ImGui::BeginChild("boss-difficulty-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("TINGKAT KESULITAN BOSS MODE", "BOSS MODE DIFFICULTY"));

            struct Diff_Option
            {
                int value;
                const char *label_en;
                const char *label_id;
            };
            const Diff_Option diffs[5] = {
                {basara::boss_mod::DIFF_EASY, "Easy###bm_d0", "Easy###bm_d0"},
                {basara::boss_mod::DIFF_NORMAL, "Normal###bm_d1", "Normal###bm_d1"},
                {basara::boss_mod::DIFF_HARD, "Hard###bm_d2", "Hard###bm_d2"},
                {basara::boss_mod::DIFF_EXTREME, "Extreme###bm_d3", "Extreme###bm_d3"},
                {basara::boss_mod::DIFF_MAXIMUM, "Maximum###bm_d4", "Maximum###bm_d4"},
            };

            const float btnH = 30.0f;
            for (int i = 0; i < 5; ++i)
            {
                if (i > 0)
                {
                    ImGui::SameLine(0.0f, 8.0f);
                }
                const bool selected = (cfg.boss_difficulty == diffs[i].value);
                if (selected)
                {
                    ImGui::PushStyleColor(ImGuiCol_Button, ui_theme::CRIMSON);
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ui_theme::CRIMSON_HOVER);
                    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ui_theme::CRIMSON_DOWN);
                }
                const float btnW = (i >= 3) ? 116.0f : 98.0f;
                if (ImGui::Button(uiT(diffs[i].label_id, diffs[i].label_en), ImVec2(btnW, btnH)))
                {
                    if (cfg.boss_difficulty != diffs[i].value)
                    {
                        cfg.boss_difficulty = diffs[i].value;
                        changed = true;
                    }
                }
                if (selected)
                {
                    ImGui::PopStyleColor(3);
                }
            }

            ImGui::Spacing();
            const char *desc_en = "";
            const char *desc_id = "";
            switch (cfg.boss_difficulty)
            {
                case basara::boss_mod::DIFF_EASY:
                    desc_en = "Easy: Up to 3 Battle Drive stocks (gained from kills or a full Basara Gauge). Using Basara Art or Battle Drive does not drain the other.";
                    desc_id = "Easy: Maksimal 3 stok Battle Drive (dari kill maupun Gauge Basara penuh). Memakai Basara Art atau Battle Drive tidak mengurangi satu sama lain.";
                    break;
                case basara::boss_mod::DIFF_HARD:
                    desc_en = "Hard: Max 1 Battle Drive stock (full Basara Gauge only — kills do not grant Drive). Using Basara Art or Battle Drive drains the other. Basara Gauge auto-refills at 45% HP or lower, and faster at Red HP.";
                    desc_id = "Hard: Maksimal 1 stok Battle Drive (hanya dari Gauge Basara penuh — kill tidak memberi Drive). Memakai salah satunya akan menguras yang lain. Gauge Basara mengisi otomatis saat HP <= 45%, dan lebih cepat saat HP merah.";
                    break;
                case basara::boss_mod::DIFF_EXTREME:
                    desc_en = "Extreme: Max 1 Battle Drive stock (full Basara Gauge only). Basara Art is locked — pressing Circle performs your Boss Charge-Up battle cry without firing Basara Art. Using Battle Drive drains your Basara Gauge. Auto-refill starts at 45% HP and speeds up at Red HP.";
                    desc_id = "Extreme: Maksimal 1 stok Battle Drive (hanya dari Gauge Basara penuh). Basara Art dikunci — menekan Lingkaran hanya melakukan charge-up & teriakan boss tanpa mengeluarkan Basara Art. Battle Drive menguras Gauge Basara. Isi otomatis mulai di HP <= 45% dan makin cepat saat HP merah.";
                    break;
                case basara::boss_mod::DIFF_MAXIMUM:
                    desc_en = "Maximum (True Boss): Builds on Extreme (Basara Art locked, 1 Drive from Basara Gauge only, Drive drains Basara). You can die during Battle Drive and take full Boss-NPC damage (no 0-HP survival or Drive armor). During Battle Drive, Basara Gauge only fills from combat hits and item pickups (passive auto-refill is frozen); outside Drive, auto-refill starts at 50% HP and speeds up at Red HP.";
                    desc_id = "Maximum (Boss Asli): Melanjutkan Extreme (Basara Art dikunci, 1 Drive hanya dari Gauge Basara, Drive menguras Basara). Kamu bisa gugur saat Battle Drive dan menerima damage penuh seperti Boss NPC. Saat Battle Drive aktif, Gauge Basara hanya terisi dari hit pertempuran & item pickup (isi otomatis pasif dibekukan); di luar Drive, isi otomatis mulai di HP <= 50% dan makin cepat saat HP merah.";
                    break;
                case basara::boss_mod::DIFF_NORMAL:
                default:
                    desc_en = "Normal (Default): Max 1 Battle Drive stock (gained from kills or a full Basara Gauge). Using Basara Art or Battle Drive does not drain the other.";
                    desc_id = "Normal (Default): Maksimal 1 stok Battle Drive (dari kill maupun Gauge Basara penuh). Memakai Basara Art atau Battle Drive tidak mengurangi satu sama lain.";
                    break;
            }
            ImGui::TextWrapped("%s", uiT(desc_id, desc_en));
            drawMutedNote(uiT("Semua aturan langsung aktif saat bertarung — ideal untuk tantangan dan kategori speedrun baru.",
                              "Rules apply immediately in battle — great for challenge runs and speedrun categories."));
        }
        ImGui::EndChild();

        ImGui::Spacing();

        // Card 2: Combat Rules.
        if (ImGui::BeginChild("boss-combat-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("ATURAN PERTEMPURAN BOSS", "BOSS COMBAT RULES"));

            changed |= ImGui::Checkbox(
                uiT("Charge-Up Boss Sebelum Skill Unik & Basara Art###bm_chg",
                    "Boss Charge-Up Before Unique Skills & Basara Art###bm_chg"),
                &cfg.boss_charge_enabled);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Karakter melakukan pose charge boss, aura menyala, dan teriakan sebelum Skill Unik (Segitiga) serta Basara penuh (Lingkaran).",
                              "Your fighter performs their boss charge pose, glowing aura, and shout before Unique Skills (Triangle) and full-gauge Basara Arts (Circle)."));
            drawMutedNote(uiT("Menekan Segitiga saat aura menyala tidak memperpanjang charge. Tidak aktif saat bertahan (R1).",
                              "Pressing Triangle during a charge will not extend or restart it. Never triggers while blocking (R1)."));
            ImGui::Unindent(24.0f);

            ImGui::Spacing();
            ImGui::BeginDisabled(!cfg.boss_charge_enabled);
            changed |= ImGui::Checkbox(
                uiT("Hyper-Armor Selama Charge-Up###bm_arm", "Hyper-Armor During Charge-Up###bm_arm"),
                &cfg.hyper_armor_enabled);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Mencegah musuh mengganggu atau menjatuhkanmu saat sedang charge.",
                              "Prevents enemies from staggering or knocking you back while charging up."));
            ImGui::Unindent(24.0f);
            ImGui::EndDisabled();

            ImGui::Spacing();
            changed |= ImGui::Checkbox(
                uiT("Gauge Basara Penuh -> +1 Battle Drive###bm_drv", "Full Basara Gauge -> +1 Battle Drive###bm_drv"),
                &cfg.basara_full_grants_drive);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Memberikan +1 stok Battle Drive setiap kali Gauge Basara mencapai penuh (mengikuti batas tingkat kesulitan di atas).",
                              "Grants +1 Battle Drive stock whenever your Basara Gauge reaches 100% (subject to the active difficulty cap above)."));
            ImGui::Unindent(24.0f);

            ImGui::Spacing();
            changed |= ImGui::Checkbox(
                uiT("Mode Transformasi & Buff Tidak Batal Saat Terkena Hit###bm_frm",
                    "Keep Form-Change Skills & Buffs Active on Hit###bm_frm"),
                &cfg.form_change_no_hit_cancel);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("War Dance (Six Claws) Date Masamune, Demon Form Oda Nobunaga, dan buff berwaktu lain tetap aktif sampai durasinya habis — sama seperti Boss NPC (tidak mengganggu Utsusemi Sasuke/Kasuga).",
                              "Date Masamune's War Dance (Six Claws), Oda Nobunaga's Chaos Form, and other timed self-buffs stay active through hits until their duration ends — just like Boss NPCs (Sasuke/Kasuga Utsusemi counters stay intact)."));
            ImGui::Unindent(24.0f);

            ImGui::Spacing();
            changed |= ImGui::Checkbox(
                uiT("Izinkan Masamune Bertahan (Guard) Saat Six Claws###bm_m6g",
                    "Allow Guarding During Masamune's Six Claws###bm_m6g"),
                &cfg.masamune_six_claws_guard);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Menghapus kunci blokir saat War Dance aktif agar Masamune bisa menangkis serangan seperti versi Boss NPC.",
                              "Removes the player-only guard lock during War Dance so Masamune can guard in Six Claws just like the Boss NPC version."));
            ImGui::Unindent(24.0f);
        }
        ImGui::EndChild();

        ImGui::Spacing();

        // Card 2B: R2 Lock-On Camera & Reticle.
        if (ImGui::BeginChild("boss-lockon-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("MODE LOCK-ON KAMERA (R2)", "CAMERA LOCK-ON MODE (R2)"));

            changed |= ImGui::Checkbox(
                uiT("Aktifkan Lock-On Kamera Tombol R2###bm_lck",
                    "Enable R2 Camera Lock-On Mode###bm_lck"),
                &cfg.lock_on_enabled);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Prioritas kunci jarak dekat/terlihat: Boss Musuh -> Perwira/Kapten -> Prajurit. Menampilkan panel target, nama, bar HP, dan penanda di atas kepala musuh.",
                              "Nearby/on-screen target priority: Enemy Bosses -> Officers/Captains -> Soldiers. Shows a top-right Sengoku target plate with name, live HP bar, torso reticle, and overhead marker."));
            drawMutedNote(uiT("Kontrol pertempuran: R2 = Kunci / Lepas  |  D-Pad Kiri/Kanan = Ganti target saat terkunci  |  Tahan Analog Kanan = Lepas kunci.",
                              "Battle controls: R2 = Toggle Lock-On  |  D-Pad Left/Right = Cycle enemies while locked on  |  Hold Right Stick = Break lock."));
            ImGui::Unindent(24.0f);
        }
        ImGui::EndChild();

        ImGui::Spacing();

        // Card 3: Charge Timing & Voices.
        if (ImGui::BeginChild("boss-tuning-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("DURASI CHARGE & SUARA", "CHARGE TIMING & VOICES"));

            ImGui::BeginDisabled(!cfg.boss_charge_enabled);

            ImGui::SetNextItemWidth(300.0f);
            changed |= ImGui::SliderInt(
                uiT("Durasi Charge###bm_dur", "Charge Duration###bm_dur"),
                &cfg.charge_duration_frames, 10, 90, "%d frames");
            ImGui::SameLine();
            ImGui::TextColored(ui_theme::KINTSUGI_GOLD, "(%.2fs)", cfg.charge_duration_frames / 60.0f);

            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(ui_theme::MUTED, "%s", uiT("Preset Cepat:", "Quick Presets:"));
            ImGui::SameLine();
            if (ImGui::SmallButton(uiT("Cepat (0.30d)###bm_p18", "Snappy (0.30s)###bm_p18")))
            {
                cfg.charge_duration_frames = 18;
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(uiT("Standar (0.50d)###bm_p30", "Standard (0.50s)###bm_p30")))
            {
                cfg.charge_duration_frames = 30;
                changed = true;
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(uiT("Dramatis (0.75d)###bm_p45", "Dramatic (0.75s)###bm_p45")))
            {
                cfg.charge_duration_frames = 45;
                changed = true;
            }

            ImGui::Spacing();
            ImGui::SetNextItemWidth(300.0f);
            const char *voice_items[] = {
                uiT("Suara Charge Boss (Default)", "Boss Charge Voice (Default)"),
                uiT("Suara Charge Boss + Suara Aksi", "Boss Voice + Action Shout"),
                uiT("Suara Aksi Saja", "Action Shout Only")};
            changed |= ImGui::Combo(
                uiT("Gaya Suara Charge###bm_vox", "Charge Voice Style###bm_vox"),
                &cfg.voice_mode, voice_items, 3);
            drawMutedNote(uiT("Memutar efek suara charge boss dan dialog teriakan karaktermu saat mengumpulkan tenaga.",
                              "Plays your fighter's boss charge sound effects and battle cries while powering up."));

            ImGui::EndDisabled();
        }
        ImGui::EndChild();

        ImGui::Spacing();

        // Card 4: Unlock Everything.
        if (ImGui::BeginChild("boss-unlock-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("BUKA SEMUA KONTEN", "UNLOCK EVERYTHING"));

            changed |= ImGui::Checkbox(
                uiT("Lewati Preview Pertarungan (Tekan Start)###bm_skipvs",
                    "Skip VS Battle Preview (Press Start)###bm_skipvs"),
                &cfg.skip_vs_preview_enabled);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Tekan Start (P1 atau P2) saat layar VS [Karakter vs Boss] muncul untuk langsung masuk ke layar loading stage.",
                              "Press Start (P1 or P2) during the [Fighter vs Boss] pre-battle splash to jump straight to the stage loading screen."));
            ImGui::Unindent(24.0f);

            ImGui::Spacing();
            changed |= ImGui::Checkbox(
                uiT("Buka Semua Sejak Awal Permainan###bm_unl",
                    "Unlock Everything From Start###bm_unl"),
                &cfg.unlock_all_enabled);
            ImGui::Indent(24.0f);
            drawMutedNote(uiT("Membuka semua 30 karakter (Lv 100), skill, senjata, armor, kostum, item, Extreme, Turnamen, stage, dan Galeri tanpa mengubah perlengkapan yang sedang kamu pakai.",
                              "Unlocks all 30 fighters (Lv 100), skills, weapons, armors, costumes, items, Extreme mode, Tournament, stages, and Gallery without changing what you have equipped."));
            ImGui::Unindent(24.0f);

            ImGui::Spacing();
            ImGui::BeginDisabled(!rdram);
            if (drawPrimaryButton(uiT("Buka Semua Sekarang###bm_unow", "Unlock Everything Now###bm_unow")))
            {
                if (basara::boss_mod::apply_unlock_all_now(rdram))
                {
                    s_bossStatus = uiT("Berhasil! Semua karakter, perlengkapan, stage, dan galeri sudah terbuka.",
                                       "Done! All fighters, gear, stages, and gallery items are now unlocked.");
                }
            }
            ImGui::EndDisabled();

            ImGui::SameLine();
            if (ImGui::Button(uiT("Kembalikan ke Default###bm_rst", "Reset to Defaults###bm_rst")))
            {
                basara::boss_mod::reset_defaults();
                s_bossStatus = uiT("Pengaturan Boss Mode dikembalikan ke default.",
                                   "Boss Mode settings reset to defaults.");
                changed = false;
            }

            if (!s_bossStatus.empty())
            {
                ImGui::Spacing();
                ImGui::TextColored(ui_theme::EMERALD, "%s", s_bossStatus.c_str());
            }
        }
        ImGui::EndChild();

        if (changed)
        {
            basara::boss_mod::set_config(cfg);
            basara::boss_mod::save_config();
            if (!prev_unlock_all && cfg.unlock_all_enabled && rdram)
            {
                basara::boss_mod::apply_unlock_all_now(rdram);
                s_bossStatus = uiT("Buka Semua diaktifkan dan langsung diterapkan.",
                                   "Unlock Everything enabled and applied.");
            }
        }
    }

    void drawAboutCreditsTab()
    {
        if (ImGui::BeginChild("about-credits-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("KREDIT & PEMBUAT", "CREDITS & ATTRIBUTION"));

            ImGui::TextColored(ui_theme::KINTSUGI_GOLD, "%s",
                               uiT("Pembuat Port PC Asli & Terjemahan EN/ID:", "Original PC Port Creator & EN/ID Translation:"));
            ImGui::BulletText("krixsan — https://github.com/krixsan/Sengoku-Basara-2-Heroes-Port-PC");
            ImGui::Indent(16.0f);
            drawMutedNote(uiT("Port PC asli Sengoku Basara 2: Heroes, launcher Windows/Linux, dan terjemahan penuh Bahasa Inggris & Indonesia.",
                              "Original native PC port of Sengoku Basara 2: Heroes, Windows/Linux launchers, and full English & Indonesian localization."));
            if (ImGui::SmallButton(uiT("Trakteer krixsan (Dukungan Sukarela)###about_trk_krix", "Support krixsan on Trakteer###about_trk_krix")))
                OpenURL("https://trakteer.id/krixsan");
            ImGui::Unindent(16.0f);

            ImGui::Spacing();
            ImGui::TextColored(ui_theme::KINTSUGI_GOLD, "%s",
                               uiT("Pembuat Boss Mode Fork & Tampilan Menu:", "Boss Mode Fork Creator & Menu Redesign:"));
            ImGui::BulletText("Schryzon — https://github.com/Schryzon/Basara-2-Heroes-Boss-Mod");
            ImGui::Indent(16.0f);
            drawMutedNote(uiT("Mod Boss Mode dengan 5 tingkat kesulitan (Easy, Normal, Hard, Extreme, Maximum), paritas form boss (War Dance & Six-Claws Guard), Lock-On kamera R2 dengan panel target Sengoku, pose & suara charge boss asli serta suara kekalahan, Buka Semua instan, perbaikan layar hitam persiapan Free Battle, peningkatan performa CPU, dan desain ulang menu F1.",
                              "Boss Mode Mod with 5 difficulties (Easy, Normal, Hard, Extreme, Maximum), Boss form-change parity (War Dance & Six-Claws Guard), stylized R2 Camera Lock-On with Sengoku target plate, authentic boss charge poses/voices and defeat voices, instant Unlock Everything, Free Battle prep fix, CPU performance boost, and redesigned F1 menu."));
            if (ImGui::SmallButton(uiT("GitHub Sponsors Schryzon###about_ghs_schryzon", "Sponsor Schryzon on GitHub###about_ghs_schryzon")))
                OpenURL("https://github.com/sponsors/Schryzon");
            ImGui::SameLine();
            if (ImGui::SmallButton(uiT("Ko-fi Schryzon###about_kofi_schryzon", "Support Schryzon on Ko-fi###about_kofi_schryzon")))
                OpenURL("https://ko-fi.com/schryzon");
            ImGui::Unindent(16.0f);

            ImGui::Spacing();
            ImGui::TextColored(ui_theme::KINTSUGI_GOLD, "%s",
                               uiT("Proyek Open-Source Pendukung:", "Open-Source Foundation:"));
            ImGui::BulletText("PS2Recomp, Dear ImGui, Raylib, SDL2, stb, and PCSX2 hardware documentation.");
        }
        ImGui::EndChild();

        ImGui::Spacing();

        if (ImGui::BeginChild("about-legal-card", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY))
        {
            drawCardTitle(uiT("LISENSI GNU GPL v3.0 & PENAFIAN HUKUM", "GNU GPL v3.0 LICENSE & LEGAL NOTICE"));

            ImGui::TextWrapped("%s",
                               uiT("Perangkat lunak ini adalah fork komunitas tidak resmi berlisensi GNU General Public License v3.0 (GPL-3.0). Disediakan APA ADANYA (AS-IS) tanpa jaminan apa pun; lihat berkas LICENSE dan DISCLAIMER.md di repositori.",
                                   "This software is an unofficial community fork licensed under the GNU General Public License v3.0 (GPL-3.0). Provided AS-IS with NO WARRANTY of any kind; see LICENSE and DISCLAIMER.md in the repository."));
            ImGui::Spacing();
            drawMutedNote(uiT("Sengoku Basara 2: Heroes adalah hak cipta (C) Capcom Co., Ltd. Proyek ini 100% gratis, non-komersial, dan tidak menyertakan file game berhak cipta. Kamu wajib memiliki salinan legal PS2 (SLPM-66848) sendiri.",
                              "Sengoku Basara 2: Heroes is copyright (C) Capcom Co., Ltd. This project is 100% free, non-commercial, and includes zero copyrighted game files. You must supply your own legal PS2 copy (SLPM-66848)."));
        }
        ImGui::EndChild();
    }

#endif
}
void PS2DebugPanel::initialize()
{
#if defined(PS2X_ENABLE_DEBUG_UI) && !defined(PLATFORM_VITA)
    if (!m_initialized)
    {
        rlImGuiSetup(true);
        applyBasaraF1Theme();
        if (basara::recomp_launcher::hasDataDir())
        {
            static std::string s_imguiIniPath = basara::recomp_launcher::dataPath("imgui.ini").string();
            ImGui::GetIO().IniFilename = s_imguiIniPath.c_str();
        }
        m_initialized = true;
    }
#endif
}

void PS2DebugPanel::shutdown()
{
#if defined(PS2X_ENABLE_DEBUG_UI) && !defined(PLATFORM_VITA)
    if (m_initialized)
    {
        rlImGuiShutdown();
        m_initialized = false;
    }
#endif
}

void PS2DebugPanel::draw(PS2Runtime &runtime)
{
#if defined(PS2X_ENABLE_DEBUG_UI) && !defined(PLATFORM_VITA)
    if (!m_initialized)
    {
        return;
    }

    static const bool s_autoOpenSettings = []()
    {
        const char *env = std::getenv("BASARA_OPEN_SETTINGS");
        return env && env[0] != '\0' && env[0] != '0';
    }();
    static bool s_appliedAutoOpen = false;
    if (s_autoOpenSettings && !s_appliedAutoOpen)
    {
        s_appliedAutoOpen = true;
        m_visible = true;
    }

    const bool padCombo = IsGamepadAvailable(0) &&
                          IsGamepadButtonDown(0, GAMEPAD_BUTTON_MIDDLE_LEFT) &&
                          IsGamepadButtonPressed(0, GAMEPAD_BUTTON_MIDDLE_RIGHT);
    if (IsKeyPressed(KEY_F1) || padCombo)
    {
        toggleVisible();
    }

    if (ps2x::gs_dump::g_replayActive.load(std::memory_order_acquire) &&
        (!m_visible || !ImGui::GetIO().WantCaptureKeyboard))
    {
        const auto snap = ps2x::gs_dump::getReplaySnapshot();
        if (IsKeyPressed(KEY_SPACE))
        {
            ps2x::gs_dump::setReplayPaused(!snap.paused);
        }
        if (IsKeyPressed(KEY_RIGHT) || IsKeyPressed(KEY_N))
        {
            ps2x::gs_dump::setReplayPaused(true);
            ps2x::gs_dump::requestReplayStep(1u);
        }
        if (IsKeyPressed(KEY_R))
        {
            ps2x::gs_dump::requestReplayRestart();
        }
    }

    if (!ps2x::gs_dump::g_replayActive.load(std::memory_order_acquire))
    {
        basara::remaster::tick(runtime.memory().getRDRAM(), PS2_RAM_SIZE);
    }

    if (!m_visible)
    {
        basara::settings::setUiOverlayVisible(false);
        return;
    }
    basara::settings::setUiOverlayVisible(true);

    rlImGuiBegin();

    const float screenW = static_cast<float>(GetScreenWidth());
    const float screenH = static_cast<float>(GetScreenHeight());
    const float maxW = std::max(400.0f, screenW - 32.0f);
    const float maxH = std::max(320.0f, screenH - 32.0f);
    const float initW = std::min(920.0f, maxW);
    const float initH = std::min(580.0f, maxH);
    ImGui::SetNextWindowPos(ImVec2(std::max(16.0f, (screenW - initW) * 0.5f),
                                   std::max(16.0f, (screenH - initH) * 0.5f)),
                            ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(initW, initH), ImGuiCond_FirstUseEver);
    static bool s_devMode = false;
    const char *wndTitle = s_devMode
        ? uiT("Sengoku Basara 2: Heroes — Boss Mode & Debugger (F1)###BasaraDbgWnd",
              "Sengoku Basara 2: Heroes — Boss Mode & Debugger (F1)###BasaraDbgWnd")
        : uiT("Sengoku Basara 2: Heroes — Menu & Boss Mode (F1)###BasaraDbgWnd",
              "Sengoku Basara 2: Heroes — Settings & Boss Mode (F1)###BasaraDbgWnd");
    if (ImGui::Begin(wndTitle, &m_visible, ImGuiWindowFlags_MenuBar))
    {
        if (ImGui::BeginMenuBar())
        {
            const basara::boss_mod::Boss_Mod_Config top_cfg = basara::boss_mod::get_config();
            const bool boss_on = basara::boss_mod::is_boss_mod_active();
            ImGui::TextColored(ui_theme::KINTSUGI_GOLD_BRIGHT, "BASARA 2");
            ImGui::SameLine();
            if (boss_on)
            {
                ImGui::TextColored(ui_theme::EMERALD, "[Boss Mode: %s]",
                                   basara::boss_mod::get_difficulty_name(top_cfg.boss_difficulty));
            }
            else
            {
                ImGui::TextColored(ui_theme::MUTED, "[Boss Mode OFF]");
            }
            ImGui::SameLine(0.0f, 18.0f);
            ImGui::Checkbox(uiT("Mode Developer###dev_mode", "Developer Mode###dev_mode"), &s_devMode);
            if (s_devMode)
                ImGui::MenuItem(uiT("Register###reg_mi", "Registers###reg_mi"), nullptr, &m_showRegisters);
            ImGui::EndMenuBar();
        }

        if (ImGui::BeginTabBar("debug-tabs"))
        {
            if (ImGui::BeginTabItem(uiT("Pengaturan###Settings", "Settings###Settings")))
            {
                drawSettingsTab(s_devMode);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Boss Mode###BossMode", "Boss Mode###BossMode")))
            {
                drawBossModeTab(runtime, s_devMode);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Kontrol###Controls", "Controls###Controls")))
            {
                drawControlsTab();
                ImGui::EndTabItem();
            }
            const char *featLbl = s_devMode
                ? uiT("Remaster###Remaster", "Remaster###Remaster")
                : uiT("Fitur & Mod###Remaster", "Features & Mods###Remaster");
            if (ImGui::BeginTabItem(featLbl))
            {
                drawRemasterTab(runtime, s_devMode);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Tentang & Kredit###AboutCredits", "About & Credits###AboutCredits")))
            {
                drawAboutCreditsTab();
                ImGui::EndTabItem();
            }
            if (s_devMode)
            {
            if (ImGui::BeginTabItem(uiT("Latihan & Cheat###Cheats", "Cheats###Cheats")))
            {
                drawCheatsTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("CPU###CPU", "CPU###CPU")))
            {
                drawCpuTab(runtime, m_showRegisters);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Thread###Threads", "Threads###Threads")))
            {
                drawThreadsTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Kernel###Kernel", "Kernel###Kernel")))
            {
                drawKernelTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("IOP/SIF###IopSif", "IOP/SIF###IopSif")))
            {
                drawIopTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Riwayat RPC###RpcHistory", "RPC History###RpcHistory")))
            {
                drawRpcHistoryTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Stik/PAD###Pad", "PAD###Pad")))
            {
                drawPadTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Berkas/CD###FileCd", "File/CD###FileCd")))
            {
                drawFileCdTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("GS (Grafis)###GS", "GS###GS")))
            {
                drawGsTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("DMA/IO###DmaIo", "DMA/IO###DmaIo")))
            {
                drawIoTab(runtime);
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Log###Logs", "Logs###Logs")))
            {
                drawLogsTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem(uiT("Memori###Memory", "Memory###Memory")))
            {
                uint32_t bytes = m_memoryBytes;
                ImGui::InputScalar(uiT("Alamat", "Address"), ImGuiDataType_U32, &m_memoryAddress, nullptr, nullptr, "%08X", ImGuiInputTextFlags_CharsHexadecimal);
                ImGui::InputScalar(uiT("Byte", "Bytes"), ImGuiDataType_U32, &bytes, nullptr, nullptr, "%u");
                m_memoryBytes = std::clamp<unsigned int>(bytes, 16u, 0x1000u);
                ImGui::SameLine();
                if (ImGui::Button("PC"))
                    m_memoryAddress = runtime.m_debugPc.load(std::memory_order_relaxed);
                ImGui::SameLine();
                if (ImGui::Button("SP"))
                    m_memoryAddress = runtime.m_debugSp.load(std::memory_order_relaxed);
                ImGui::SameLine();
                if (ImGui::Button("GP"))
                    m_memoryAddress = runtime.m_debugGp.load(std::memory_order_relaxed);
                ImGui::Separator();
                drawHexDump(runtime.memory().getRDRAM(), m_memoryAddress, m_memoryBytes);
                ImGui::EndTabItem();
            }
            } // if (s_devMode)
            ImGui::EndTabBar();
        }
    }
    ImGui::End();

    rlImGuiEnd();
#else
    (void)runtime;
#endif
}
