#include "projector_report.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "repair_log.h"

static void append(wchar_t *out, size_t cch, const wchar_t *text)
{
    size_t used = wcslen(out);
    if (used + 1 >= cch) return;
    _snwprintf(out + used, cch - used, L"%ls", text);
    out[cch - 1] = L'\0';
}

static void appendf(wchar_t *out, size_t cch, const wchar_t *format, ...)
{
    wchar_t line[2048];
    va_list args;
    va_start(args, format);
    _vsnwprintf(line, sizeof(line) / sizeof(line[0]), format, args);
    va_end(args);
    line[2047] = L'\0';
    append(out, cch, line);
}

const wchar_t *projector_report_input_name(const PrjDevice *device, int code)
{
    int i;
    static wchar_t fallback[16];
    if (device != NULL) {
        for (i = 0; i < device->input_count; ++i) {
            if (device->inputs[i].code == code && device->inputs[i].name[0])
                return device->inputs[i].name;
        }
    }
    _snwprintf(fallback, 16, L"输入 %02X", code);
    return fallback;
}

void projector_report_format_code(int code, wchar_t *out, size_t cch)
{
    if (out == NULL || cch == 0) return;
    _snwprintf(out, cch, L"%02X", code);
    out[cch - 1] = L'\0';
}

static const wchar_t *power_text(int power)
{
    switch (power) {
    case 0: return L"待机";
    case 1: return L"开机/点亮";
    case 2: return L"冷却中";
    case 3: return L"预热中";
    default: return L"未知";
    }
}

static void choose_conclusion(PrjDiagnosis *d)
{
    int external = d->displays.external_count;
    int erst = prj_pjl_max_error(&d->pjl);

    if (erst == 2) {
        wcscpy(d->conclusion, L"投影仪报告了明确的错误状态；请优先检查散热、灯泡盖、滤网或灯泡。");
        wcscpy(d->next_step,
               L"保留下方 ERST 原始状态码。若温度或风扇为错误，请停止继续长时间使用，检查进/出风口是否被遮挡并联系运维；不要在未断电冷却时拆机。程序不会清除错误或重启投影仪。");
        return;
    }
    if (erst == 1) {
        wcscpy(d->conclusion, L"投影仪报告了警告状态，需要结合原始码检查维护项。");
        wcscpy(d->next_step,
               L"查看技术明细中的风扇、灯泡、温度、盖板、滤网和其他状态。警告不等于已经损坏；若画面同时变暗、闪烁或过热，请暂停会议使用并联系运维。");
        return;
    }
    if (!d->display_collected) {
        wcscpy(d->conclusion, L"本次是按房间只读查询，未重新检测笔记本的视频链路。");
        wcscpy(d->next_step,
               L"以下 PJLink 状态只对应所选房间的已登记地址，不能证明当前笔记本画面已连接到该投影仪。若需检查信号、EDID 和颜色，请返回电脑旁执行“重新检测”。");
        return;
    }
    if (external == 0) {
        wcscpy(d->conclusion, L"Windows 当前没有发现活动的外接显示器，尚未获得投影仪视频输出证据。");
        wcscpy(d->next_step,
               L"先按笔记本的视频输出快捷键，选择“复制”或“扩展”，再检查 HDMI/VGA 线和转接头是否插紧。若仍无画面，可按房间只读查询投影仪输入和电源；不要先反复调整颜色。");
        return;
    }
    if (d->match == PRJ_MATCH_AMBIGUOUS) {
        wcscpy(d->conclusion, L"显示设备与房间档案的对应关系不唯一，已阻止网络自动连接和参数写入。");
        wcscpy(d->next_step,
               L"可能是同一 DeviceKey 配置了多个房间、多台外接显示分别命中，或某个显示的序列号存在冲突。请核对下方全部设备路径和房间配置；目前可按房间只读查询，或先使用测试图判断画面。");
        return;
    }
    if (d->match == PRJ_MATCH_IDENTITY) {
        wcscpy(d->conclusion, L"已发现外接显示，但无法取得完整、可信的 EDID 身份，不能可靠对应到某个房间。");
        wcscpy(d->next_step,
               L"检查转接头、延长器或接口是否影响识别；可手动选择房间做只读 PJLink 查询。未确认设备身份前，输入切换和参数修改不会开放。");
        return;
    }
    if (d->match == PRJ_MATCH_NONE &&
        d->config_load_result < 0) {
        wcscpy(d->conclusion, L"投影仪配置读取或校验失败，当前不能把显示设备可靠对应到房间或 PJLink 地址。");
        wcscpy(d->next_step,
               L"请核对 EXE 同目录的 projector-targets.ini 是否可读取、大小是否不超过 1 MiB、编码是否受支持，以及房间名、DeviceKey、IP 和端口是否合法。修正后重新检测；通用显示检测和全屏测试图仍可使用。");
        return;
    }
    if (d->match == PRJ_MATCH_NONE && d->config_load_result == 0) {
        wcscpy(d->conclusion, L"未找到 projector-targets.ini，因此没有可用于自动匹配和 PJLink 查询的房间档案。");
        wcscpy(d->next_step,
               L"通用显示检测和全屏测试图仍可使用。需要网络查询时，请把运维者提供的投影仪 INI 放到 EXE 同一目录后重新检测；不要从网上下载不明配置。");
        return;
    }
    if (d->match == PRJ_MATCH_NONE) {
        wcscpy(d->conclusion, L"当前显示设备尚未登记，通用本机检测仍可使用，但不会自动连接旧房间的投影仪地址。");
        wcscpy(d->next_step,
               L"如果刚更换投影仪，请把技术明细中的完整 DeviceKey 填入对应房间配置；也可手动选择房间只读查询。请勿把旧投影仪的地址或颜色基线套用到新设备。");
        return;
    }
    if (d->pjl_result.connection_state == PRJ_STATE_FAILED) {
        wcscpy(d->conclusion, L"本机显示检测已完成，但无法连接配置的 PJLink 地址；这不是投影仪硬件损坏的直接证据。");
        wcscpy(d->next_step,
               L"核对投影仪是否开机、是否接入同一网络、IP/端口是否变更，以及 VLAN、防火墙或 PJLink 设置。可继续使用 DDC/测试图；若只需现场排查，请检查视频线和当前输入源。");
        return;
    }
    if (d->pjl_result.authentication_required) {
        wcscpy(d->conclusion, L"投影仪要求 PJLink 认证，当前版本不支持密码登录。");
        wcscpy(d->next_step,
               L"本次未尝试密码，也未保存任何密码。请联系运维通过投影仪菜单或厂商工具检查；本机显示检测和测试图仍可使用。");
        return;
    }
    if (d->selected_display >= 0 &&
        d->displays.displays[d->selected_display].icc_state == PRJ_STATE_WARNING) {
        wcscpy(d->conclusion, L"当前颜色配置文件的读取或关联存在异常线索，但不能据此认定偏色由 ICC 造成。");
        wcscpy(d->next_step,
               L"先使用测试图比较灰阶和纯色，再打开 Windows 颜色管理由运维核对配置。程序不会自动重置 ICC、Gamma 或显卡颜色。");
        return;
    }
    if (d->selected_display >= 0 &&
        d->displays.displays[d->selected_display].gamma_suspicious) {
        wcscpy(d->conclusion, L"Gamma 曲线存在自定义调整线索，可能与夜间模式、显卡颜色增强或校色软件有关。");
        wcscpy(d->next_step,
               L"检查正在运行的颜色/护眼/显卡软件，记录调整前状态后由运维处理。当前版本不会自动还原 Gamma；仅凭曲线不能判定投影仪色轮或面板故障。");
        return;
    }
    if (d->pjl.query[PRJ_Q_LAMP] == PRJ_STATE_NORMAL) {
        wcscpy(d->conclusion, L"已获得显示和投影仪状态，但没有足够证据确定单一硬件根因。");
        wcscpy(d->next_step,
               L"使用测试图区分整体偏暗、偏色、模糊、裁切或局部异常，并核对 PJLink 当前输入和灯泡维护信息。若画面仍异常，请把完整报告交给运维；不要仅凭灯泡小时数直接更换灯泡。");
        return;
    }
    wcscpy(d->conclusion, L"软件检测未发现明确的可自动修复错误，但这不代表投影仪硬件完全正常。");
    wcscpy(d->next_step,
           L"请使用全屏测试图观察实际画面，检查镜头、对焦、物理位置、环境光、线缆和输入源。若问题持续，保存报告并联系运维进一步现场判断。");
}

static void format_edid(wchar_t *out, size_t cch, const PrjDisplay *display)
{
    const PrjEdidInfo *e = &display->edid_info;
    appendf(out, cch, L"  设备：%ls / %ls\r\n", display->device_name,
            display->device_string);
    appendf(out, cch, L"  路径：%ls\r\n", display->device_id);
    appendf(out, cch, L"  当前模式：%dx%d@%dHz，%dbpp；活动=%d，内置可能=%d\r\n",
            display->width, display->height, display->refresh,
            display->bits_per_pixel, display->active, display->likely_internal);
    if (display->edid_size >= 128) {
        appendf(out, cch,
                L"  EDID：注册表总长=%u，参与解析=%u，有效=%d，厂商=%ls，产品=%04X，生产=%d年第%d周，完整键=%ls\r\n",
                (unsigned)display->edid_total_size,
                (unsigned)display->edid_size, e->valid, e->manufacturer,
                e->product_code, e->year, e->manufacture_week, e->device_key);
        appendf(out, cch,
                L"  候选键（不含序列号）：%ls；身份完整=%d\r\n",
                e->candidate_key, e->key_complete);
    } else {
        appendf(out, cch, L"  EDID 不可用：Win32=%lu；模式错误=%lu\r\n",
                display->edid_error, display->mode_error);
    }
    appendf(out, cch,
            L"  ICC 状态：%ls，错误=%lu，文件可打开=%d，路径=%ls\r\n",
            prj_state_text(display->icc_state), display->icc_error,
            display->icc_openable, display->icc_path);
    appendf(out, cch,
            L"  Gamma：读取=%d，可疑自定义调整=%d，最大偏差=%u（仅为线索）\r\n",
            display->gamma_read, display->gamma_suspicious,
            display->gamma_max_deviation);
}

static const wchar_t *match_text(PrjMatch match)
{
    switch (match) {
    case PRJ_MATCH_UNIQUE: return L"唯一匹配";
    case PRJ_MATCH_AMBIGUOUS: return L"匹配歧义，禁止写入";
    case PRJ_MATCH_MANUAL: return L"手动房间，只读";
    case PRJ_MATCH_IDENTITY: return L"身份不足";
    case PRJ_MATCH_NONE:
    default: return L"未登记";
    }
}

void projector_report_build(PrjDiagnosis *d, RepairContext *log)
{
    int i;
    const PrjDevice *device = NULL;

    if (d == NULL) return;
    d->output[0] = L'\0';
    d->conclusion[0] = L'\0';
    d->next_step[0] = L'\0';
    choose_conclusion(d);
    if (d->config != NULL && d->profile_index >= 0 &&
        d->profile_index < d->config->count)
        device = &d->config->devices[d->profile_index];

    append(d->output, PRJ_REPORT_CCH, L"【主结论】\r\n");
    append(d->output, PRJ_REPORT_CCH, d->conclusion);
    append(d->output, PRJ_REPORT_CCH, L"\r\n\r\n【现在怎么做】\r\n");
    append(d->output, PRJ_REPORT_CCH, d->next_step);
    append(d->output, PRJ_REPORT_CCH, L"\r\n");
    if (d->observation[0]) {
        appendf(d->output, PRJ_REPORT_CCH, L"\r\n使用人对修复后画面的观察：%ls\r\n",
                d->observation);
    }

    append(d->output, PRJ_REPORT_CCH, L"\r\n【设备与匹配】\r\n");
    appendf(d->output, PRJ_REPORT_CCH,
            L"房间：%ls；手动房间只读=%d；匹配状态=%ls；配置档案索引=%d\r\n",
            d->room[0] ? d->room : L"未确认", d->manual_room,
            match_text(d->match), d->profile_index);
    appendf(d->output, PRJ_REPORT_CCH,
            L"配置：加载结果=%d（1=解析完成，0=文件缺失，-1=读取或校验失败），实际载入档案数=%d，有效房间数=%d，错误/重复/超限计数=%d；显示链路本次已采集=%d\r\n",
            d->config_load_result, d->config_loaded_count, d->config_count,
            d->config_errors, d->display_collected);
    if (d->config_errors) {
        append(d->output, PRJ_REPORT_CCH,
               L"配置存在错误：非法值、重复房间或超过 8 个档案的部分不会用于自动控制。请核对 EXE 同目录的 projector-targets.ini。\r\n");
    }
    if (d->pjl_result.connected) {
        appendf(d->output, PRJ_REPORT_CCH,
                L"PJLink：已连接，有效数据响应 %d 项，ERR 响应 %d 项；写命令已发送=%d，设备接受 OK=%d，回读确认=%d\r\n",
                d->pjl.valid_responses, d->pjl.error_responses,
                d->pjl_result.write_sent, d->pjl_result.write_accepted,
                d->pjl_result.write_confirmed);
    } else {
        appendf(d->output, PRJ_REPORT_CCH,
                L"PJLink：%ls，错误码=%lu，需要认证=%d；写命令已发送=%d，设备接受 OK=%d，回读确认=%d\r\n",
                prj_state_text(d->pjl_result.connection_state),
                d->pjl_result.error_code,
                d->pjl_result.authentication_required,
                d->pjl_result.write_sent, d->pjl_result.write_accepted,
                d->pjl_result.write_confirmed);
    }

    append(d->output, PRJ_REPORT_CCH, L"\r\n【显示与颜色技术明细】\r\n");
    for (i = 0; i < d->displays.count; ++i)
        format_edid(d->output, PRJ_REPORT_CCH, &d->displays.displays[i]);

    append(d->output, PRJ_REPORT_CCH, L"\r\n【DDC/CI】\r\n");
    appendf(d->output, PRJ_REPORT_CCH,
            L"尝试=%d，能力读取=%d，可用=%d\r\n能力字符串（ASCII）：%S\r\n",
            d->ddc.attempted, d->ddc.capabilities_read, d->ddc.available,
            d->ddc.capabilities);
    appendf(d->output, PRJ_REPORT_CCH,
            L"亮度：声明=%d，成功读取=%d，最近值=%d，最大=%d，错误=%lu\r\n",
            d->ddc.brightness.supported_by_caps, d->ddc.brightness.queried,
            d->ddc.brightness.value, d->ddc.brightness.maximum,
            d->ddc.brightness.error);
    appendf(d->output, PRJ_REPORT_CCH,
            L"对比度：声明=%d，成功读取=%d，最近值=%d，最大=%d，错误=%lu\r\n",
            d->ddc.contrast.supported_by_caps, d->ddc.contrast.queried,
            d->ddc.contrast.value, d->ddc.contrast.maximum,
            d->ddc.contrast.error);
    appendf(d->output, PRJ_REPORT_CCH,
            L"输入：声明=%d，成功读取=%d，最近值=%02X，错误=%lu\r\n",
            d->ddc.input.supported_by_caps, d->ddc.input.queried,
            d->ddc.input.value, d->ddc.input.error);
    if (d->level_write_attempted) {
        appendf(d->output, PRJ_REPORT_CCH,
                L"参数应用记录%s：%s，目标=%d，写前值=%d（有效=%d），已发送=%d，回读确认=%d，回读值=%d（有效=%d），回读错误=%lu\r\n",
                d->level_restore ? L"（恢复前）" : L"",
                d->level_write_contrast ? L"对比度" : L"亮度",
                d->level_write_target, d->level_before_value,
                d->level_before_valid, d->level_write_sent,
                d->level_write_confirmed, d->level_readback,
                d->level_readback_valid, d->level_readback_error);
    }
    if (d->level_restore) {
        int channel;
        for (channel = 0; channel < 2; ++channel) {
            if (!d->restore_attempted[channel]) continue;
            appendf(d->output, PRJ_REPORT_CCH,
                    L"恢复操作：%s，原目标值=%d，写前值=%d，已发送=%d，回读确认=%d，回读值=%d，回读错误=%lu\r\n",
                    channel == 0 ? L"亮度" : L"对比度",
                    d->restore_target[channel], d->restore_before[channel],
                    d->restore_sent[channel], d->restore_confirmed[channel],
                    d->restore_readback[channel], d->restore_error[channel]);
        }
    }

    append(d->output, PRJ_REPORT_CCH, L"\r\n【PJLink 技术明细】\r\n");
    if (d->pjl.query[PRJ_Q_POWER] == PRJ_STATE_NORMAL)
        appendf(d->output, PRJ_REPORT_CCH, L"电源：%ls（状态 %d）\r\n",
                power_text(d->pjl.power), d->pjl.power);
    else
        appendf(d->output, PRJ_REPORT_CCH, L"电源：%ls\r\n",
                prj_state_text(d->pjl.query[PRJ_Q_POWER]));
    if (d->pjl.query[PRJ_Q_INPUT] == PRJ_STATE_NORMAL)
        appendf(d->output, PRJ_REPORT_CCH, L"最近回读输入：%02X；", d->pjl.input);
    else
        appendf(d->output, PRJ_REPORT_CCH, L"输入读取：%ls；",
                prj_state_text(d->pjl.query[PRJ_Q_INPUT]));
    if (d->input_target >= 0) {
        appendf(d->output, PRJ_REPORT_CCH,
                L"本次目标=%02X，操作前缓存=%02X（有效=%d），写后独立回读=%d；",
                d->input_target, d->input_before, d->input_before_valid,
                d->pjl_result.current_input_after_write);
    }
    append(d->output, PRJ_REPORT_CCH, L"可选输入：");
    for (i = 0; i < d->pjl.input_count; ++i)
        appendf(d->output, PRJ_REPORT_CCH, L"%s%02X", i ? L" " : L"",
                d->pjl.inputs[i]);
    append(d->output, PRJ_REPORT_CCH, L"\r\n");
    if (d->pjl.erst_known && d->pjl.raw_erst[0] != '\0') {
        appendf(d->output, PRJ_REPORT_CCH,
                L"ERST 状态=%ls，原始码：%S；风扇=%d，灯泡=%d，温度=%d，盖板=%d，滤网=%d，其他=%d\r\n",
                prj_state_text(d->pjl.query[PRJ_Q_ERST]), d->pjl.raw_erst,
                d->pjl.erst[0], d->pjl.erst[1], d->pjl.erst[2],
                d->pjl.erst[3], d->pjl.erst[4], d->pjl.erst[5]);
    } else {
        appendf(d->output, PRJ_REPORT_CCH, L"ERST：%ls（尚无完整可靠的六位状态码）\r\n",
                prj_state_text(d->pjl.query[PRJ_Q_ERST]));
    }
    append(d->output, PRJ_REPORT_CCH,
           L"ERST 每位：0=无错误或无法检测，1=警告，2=错误；0 不代表传感器一定存在。\r\n");
    for (i = 0; i < d->pjl.lamp_count; ++i) {
        appendf(d->output, PRJ_REPORT_CCH,
                L"灯泡 %d：%u 小时，协议亮灭状态=%d（0 熄灭，1 点亮，不是故障等级）\r\n",
                i + 1, d->pjl.lamps[i].hours, d->pjl.lamps[i].lit);
    }
    appendf(d->output, PRJ_REPORT_CCH,
            L"设备名：%S；厂商：%S；型号：%S；信息：%S；类别：%d\r\n",
            d->pjl.name, d->pjl.manufacturer, d->pjl.product,
            d->pjl.info, d->pjl.pj_class);
    append(d->output, PRJ_REPORT_CCH,
           L"\r\n说明：未测试、不支持、读取失败和正常是不同状态；EDID 不证明画面正常，ICC 不是实测校色报告，PJLink 不可达不等于硬件损坏。\r\n");
    if (log != NULL && log->log_path[0]) {
        appendf(d->output, PRJ_REPORT_CCH, L"\r\n详细日志：%ls\r\n",
                log->log_path);
    }
    (void)device;
    d->has_run = 1;
    if (log != NULL) {
        repair_log(log, L"Projector conclusion: %ls", d->conclusion);
        repair_log(log, L"Projector next step: %ls", d->next_step);
    }
}
