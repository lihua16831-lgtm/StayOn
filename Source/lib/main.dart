import 'dart:async';
import 'dart:convert';
import 'dart:io';

import 'package:flutter/material.dart';
import 'package:flutter/services.dart';

const cream = Color(0xFFFFF8F2),
    ink = Color(0xFF190300),
    orange = Color(0xFFFB5E0D),
    muted = Color(0xff79645b),
    border = Color(0xffeaded4),
    rust = Color(0xffaa3904);
const radius = BorderRadius.all(Radius.circular(16));
void main() => runApp(
      MaterialApp(
        debugShowCheckedModeBanner: false,
        title: 'StayOn',
        theme: ThemeData(
          useMaterial3: true,
          scaffoldBackgroundColor: cream,
          fontFamily: 'Microsoft YaHei UI',
          colorScheme: ColorScheme.fromSeed(
            seedColor: orange,
            primary: rust,
            surface: cream,
            onSurface: ink,
          ),
          splashFactory: NoSplash.splashFactory,
          tooltipTheme: const TooltipThemeData(
            waitDuration: Duration(milliseconds: 500),
          ),
        ),
        home: const Home(),
      ),
    );

String get base => File(Platform.resolvedExecutable).parent.path;
String get storage =>
    (Platform.environment['LOCALAPPDATA'] ?? '') + r'\StayOnData\';
Future<String> run(List<String> args) async {
  final p = await Process.run(
    '$base\\Guard.exe',
    args,
    stdoutEncoding: utf8,
    stderrEncoding: null,
  );
  if (p.exitCode != 0)
    throw Exception(
      p.stdout == '' ? '后台操作失败（错误码 ' + p.exitCode.toString() + '）' : p.stdout,
    );
  return p.stdout as String;
}

String clock(dynamic value) {
  if (value == null || value == 0) return '—';
  final d = DateTime.fromMillisecondsSinceEpoch(value * 1000);
  String f(int n) => n.toString().padLeft(2, '0');
  return f(d.hour) + ':' + f(d.minute) + ':' + f(d.second);
}

TextStyle txt(double n, [Color c = ink, FontWeight w = FontWeight.w500]) =>
    TextStyle(fontSize: n, color: c, fontWeight: w, height: 1.42);
const bold = FontWeight.w700;

class Home extends StatefulWidget {
  const Home({super.key});
  @override
  State<Home> createState() => _Home();
}

class _Home extends State<Home> with WidgetsBindingObserver {
  final interval = TextEditingController(text: '10');
  Map status = {};
  String lastSnapshot = "";
  String backup = '',
      exe = '',
      profile = '',
      label = '',
      notice = '',
      queryError = '';
  bool taskKnown = false;
  Future<void> readTask() async {
    final state = await run(['query']);
    taskKnown = state == 'true' || state == 'false';
    auto = state == 'true';
  }

  bool autoWifi = false;
  bool awake = true,
      auto = false,
      saving = false,
      loading = true,
      reading = false,
      dirty = false;
  bool get live => status.containsKey('paused');
  bool get paused => status['paused'] == true;
  bool get busy => status['busy'] == true;
  Timer? timer;
  @override
  void initState() {
    super.initState();
    WidgetsBinding.instance.addObserver(this);
    init();
  }

  @override
  void dispose() {
    WidgetsBinding.instance.removeObserver(this);
    timer?.cancel();
    interval.dispose();
    super.dispose();
  }

  Future<void> init() async {
    try {
      final f = File(storage + 'settings.txt');
      if (await f.exists()) {
        final x = await f.readAsLines();
        if (x.length >= 4) {
          exe = x[0];
          profile = label = x[1];
          interval.text = x[2];
          awake = x[3] == '1';
          if (x.length > 4) backup = x[4];
          autoWifi = x.length > 5 && x[5] == '1';
        }
      }
      await refresh();
      await readTask();
    } catch (e) {
      notice = '读取设置失败  $e';
    }
    if (!mounted) return;
    setState(() => loading = false);
    syncPolling(WidgetsBinding.instance.lifecycleState, initial: true);
  }

  @override
  void didChangeAppLifecycleState(AppLifecycleState state) {
    syncPolling(state);
  }

  void syncPolling(AppLifecycleState? state, {bool initial = false}) {
    if (state == AppLifecycleState.hidden || state == AppLifecycleState.paused) {
      timer?.cancel();
      timer = null;
    } else if (!loading && timer == null) {
      timer = Timer.periodic(const Duration(seconds: 4), (_) => refresh());
      if (!initial) unawaited(refresh());
    }
  }

  Future<void> refresh() async {
    if (reading) return;
    reading = true;
    try {
      final snapshot = await run(['status']);
      if (snapshot == lastSnapshot && queryError.isEmpty) return;
      final state = jsonDecode(snapshot) as Map;
      lastSnapshot = snapshot;
      if (mounted)
        setState(() {
          status = state;
          queryError = '';
        });
    } catch (e) {
      if (mounted) setState(() => queryError = '无法读取后台状态');
    } finally {
      reading = false;
    }
  }

  void change(VoidCallback fn) {
    setState(() {
      fn();
      dirty = true;
      notice = '';
    });
  }

  void message(String s) {
    if (!mounted) return;
    ScaffoldMessenger.of(context)
      ..hideCurrentSnackBar()
      ..showSnackBar(SnackBar(content: Text(s), backgroundColor: ink));
  }

  Future<void> action(String op) async {
    try {
      await run([op]);
      await Future<void>.delayed(const Duration(milliseconds: 180));
      await refresh();
    } catch (e) {
      message('$e');
    }
  }

  Future<void> save() async {
    final t = int.tryParse(interval.text) ?? 0;
    if (exe.isEmpty || profile.isEmpty || t < 1 || t > 1440) {
      setState(
        () => notice = exe.isEmpty
            ? '请选择 UU 远程的程序文件'
            : profile.isEmpty
                ? '请从列表选择一个已保存的 Wi-Fi'
                : '检查间隔应在 1 至 1440 分钟之间',
      );
      return;
    }
    setState(() {
      saving = true;
      notice = '';
    });
    try {
      await run([
        'save',
        exe,
        profile,
        '$t',
        awake ? '1' : '0',
        taskKnown ? (auto ? '1' : '0') : 'keep',
        backup,
        autoWifi ? '1' : '0',
      ]);
      for (int attempt = 0; attempt < 12; attempt++) {
        await Future<void>.delayed(const Duration(milliseconds: 300));
        await refresh();
        if (live) break;
      }
      if (!live) throw Exception('暂未检测到守护进程，请稍后查看状态');
      dirty = false;
      message('设置已保存，后台守护已开启');
    } catch (e) {
      notice = e.toString().replaceFirst('Exception: ', '');
      try {
        await readTask();
      } catch (_) {}
    }
    if (mounted) setState(() => saving = false);
  }

  Future<void> pickExe() async {
    try {
      final p = await run(['pick']);
      if (p.isNotEmpty && mounted) change(() => exe = p);
    } catch (e) {
      message('$e');
    }
  }

  Future<void> networks([bool secondary = false]) async {
    final choice = await showDialog<Map>(
      context: context,
      builder: (_) => const NetworkPicker(),
    );
    if (choice == null || !mounted) return;
    if (choice['profile'] == (secondary ? profile : backup)) {
      message('主网络和备用网络需要分别选择不同的 Wi-Fi');
      return;
    }
    change(() {
      if (secondary) {
        backup = choice['profile'];
        return;
      }
      profile = choice['profile'];
      label = choice['name'];
    });
  }

  Future<void> logs() async {
    final f = File(storage + 'events.log');
    var lines = <String>[];
    try {
      if (await f.exists())
        lines = (await f.readAsLines()).reversed.take(150).toList();
    } catch (e) {
      message('$e');
      return;
    }
    if (!mounted) return;
    showDialog(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('守护记录'),
        content: SizedBox(
          width: 610,
          height: 390,
          child: lines.isEmpty
              ? const Center(child: Text('还没有记录'))
              : ListView.separated(
                  itemCount: lines.length,
                  separatorBuilder: (_, i) =>
                      const Divider(color: border, height: 24),
                  itemBuilder: (_, i) =>
                      SelectableText(lines[i], style: txt(13)),
                ),
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(ctx),
            child: const Text('关闭'),
          ),
        ],
      ),
    );
  }

  Widget area(Widget child) => Container(
        padding: const EdgeInsets.symmetric(horizontal: 22, vertical: 18),
        decoration: BoxDecoration(
          color: Colors.white,
          borderRadius: radius,
          border: Border.all(color: border),
        ),
        child: child,
      );
  Widget pick(
    IconData icon,
    String name,
    String value,
    String hint,
    VoidCallback tap,
  ) =>
      InkWell(
        onTap: tap,
        borderRadius: radius,
        child: Padding(
          padding: const EdgeInsets.symmetric(vertical: 12),
          child: Row(
            children: [
              Container(
                width: 38,
                height: 38,
                decoration: BoxDecoration(
                  color: cream,
                  borderRadius: BorderRadius.circular(11),
                ),
                child: Icon(icon, size: 21, color: rust),
              ),
              const SizedBox(width: 14),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(name, style: txt(14, ink, bold)),
                    const SizedBox(height: 3),
                    Tooltip(
                      message: value.isEmpty ? hint : value,
                      child: Text(
                        value.isEmpty ? hint : value,
                        maxLines: 1,
                        overflow: TextOverflow.ellipsis,
                        style: txt(12, muted),
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 8),
              Text(value.isEmpty ? '选择' : '更换', style: txt(13, rust, bold)),
              const Icon(Icons.chevron_right_rounded, size: 18, color: rust),
            ],
          ),
        ),
      );
  Widget toggle(String text, String hint, bool val, ValueChanged<bool>? on) =>
      Row(
        children: [
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(text, style: txt(14, ink, bold)),
                Text(hint, style: txt(12, muted)),
              ],
            ),
          ),
          Switch(
            value: val,
            activeTrackColor: orange,
            activeThumbColor: ink,
            onChanged: on,
          ),
        ],
      );
  Widget stat(IconData icon, String key, String value) => Expanded(
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            Row(
              children: [
                Icon(icon, color: const Color(0xffff985e), size: 17),
                const SizedBox(width: 7),
                Text(key, style: txt(12, const Color(0xffe0c8bb))),
              ],
            ),
            const SizedBox(height: 7),
            Tooltip(
              message: value,
              child: Text(
                value,
                style: txt(14, cream, bold),
                overflow: TextOverflow.ellipsis,
                maxLines: 2,
              ),
            ),
          ],
        ),
      );
  Widget summary() {
    final bool off = !live || paused;
    final heading = !live
        ? '尚未开启守护'
        : paused
            ? '守护已暂停'
            : busy
                ? '正在检查'
                : '守护运行中';
    final wifi = (status['wifi'] ?? '等待检查') as String;
    final current = (status['active'] ?? '') as String;
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 24, vertical: 20),
      decoration: BoxDecoration(
        borderRadius: BorderRadius.circular(20),
        gradient: const RadialGradient(
          center: Alignment(1.03, -1.2),
          radius: 1.55,
          colors: [Color(0xffa43507), Color(0xff431307), ink],
        ),
      ),
      child: Column(
        children: [
          Row(
            children: [
              Container(
                width: 11,
                height: 11,
                decoration: BoxDecoration(
                  shape: BoxShape.circle,
                  color: off ? const Color(0xffc7aea0) : orange,
                  boxShadow: [
                    if (!off)
                      const BoxShadow(
                        color: Color(0x66fb5e0d),
                        blurRadius: 12,
                        spreadRadius: 3,
                      ),
                  ],
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(heading, style: txt(23, cream, bold)),
                    const SizedBox(height: 4),
                    Text(
                      queryError.isNotEmpty
                          ? queryError
                          : !live
                              ? '选择守护目标，保存后开始第一次检查'
                              : paused
                                  ? '自动检查和防睡眠已暂停'
                                  : busy
                                      ? '正在检查 UU 进程与无线网络'
                                      : '上次检查  ' +
                                          clock(status['last']) +
                                          '      下次  ' +
                                          clock(status['next']),
                      style: txt(12, const Color(0xffe3cabb)),
                    ),
                  ],
                ),
              ),
              if (live) ...[
                TextButton(
                  onPressed: () => action('pause'),
                  child: Text(paused ? '恢复守护' : '暂停', style: txt(13, cream)),
                ),
                const SizedBox(width: 6),
                if (!paused)
                  FilledButton.icon(
                    style: FilledButton.styleFrom(
                      backgroundColor: cream,
                      foregroundColor: ink,
                      disabledForegroundColor: cream,
                    ),
                    onPressed: busy ? null : () => action('check'),
                    icon: const Icon(Icons.refresh_rounded, size: 18),
                    label: const Text('立即检查'),
                  ),
              ],
            ],
          ),
          const Divider(color: Color(0x33fff8f2), height: 32),
          Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              stat(
                Icons.desktop_windows_outlined,
                'UU 远程',
                off ? '未检查' : status['uu'] ?? '等待检查',
              ),
              stat(
                Icons.wifi_rounded,
                'Wi-Fi',
                off
                    ? '未检查'
                    : current.isNotEmpty && !wifi.startsWith('已')
                        ? '当前 ' + current + ' · ' + wifi
                        : wifi,
              ),
              stat(
                Icons.light_mode_outlined,
                '防止睡眠',
                status['awake'] == true
                    ? '已启用'
                    : !off && awake && !dirty
                        ? '请求未生效'
                        : '未启用',
              ),
            ],
          ),
        ],
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final targets = area(
      Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text('守护目标', style: txt(17, ink, bold)),
          const SizedBox(height: 10),
          pick(Icons.computer_rounded, 'UU 远程', exe, '选择被控端的 .exe 文件', pickExe),
          const Divider(height: 12, color: border),
          pick(
            Icons.wifi_rounded,
            '主 Wi-Fi',
            label,
            '从附近或已保存的网络中选择',
            () => networks(),
          ),
          const Divider(height: 8, color: border),
          Row(
            children: [
              Expanded(
                child: pick(
                  Icons.wifi_find_rounded,
                  '备用 Wi-Fi',
                  backup,
                  '主网络不可用时自动尝试',
                  () => networks(true),
                ),
              ),
              if (backup.isNotEmpty)
                IconButton(
                  onPressed: () => change(() => backup = ''),
                  tooltip: '清除备用网络',
                  icon: const Icon(Icons.close, size: 17),
                ),
            ],
          ),
          const Divider(height: 18, color: border),
          Text('优先连接主网络。切换 Wi-Fi 可能短暂断开远控。', style: txt(12, muted)),
        ],
      ),
    );
    final prefs = area(
      Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text('运行设置', style: txt(17, ink, bold)),
          const SizedBox(height: 18),
          Row(
            children: [
              Expanded(child: Text('检查间隔', style: txt(14, ink, bold))),
              SizedBox(
                width: 76,
                child: TextField(
                  controller: interval,
                  textAlign: TextAlign.center,
                  inputFormatters: [
                    FilteringTextInputFormatter.digitsOnly,
                    LengthLimitingTextInputFormatter(4),
                  ],
                  onChanged: (_) => change(() {}),
                  keyboardType: TextInputType.number,
                  decoration: InputDecoration(
                    isDense: true,
                    filled: true,
                    fillColor: cream,
                    contentPadding: const EdgeInsets.all(11),
                    border: OutlineInputBorder(
                      borderRadius: BorderRadius.circular(10),
                      borderSide: BorderSide.none,
                    ),
                  ),
                ),
              ),
              const SizedBox(width: 10),
              Text('分钟', style: txt(13, muted)),
            ],
          ),
          const Divider(height: 24, color: border),
          toggle(
            '自动开启 Wi-Fi',
            '手动关闭也会重开，临时断网请先暂停',
            autoWifi,
            (v) => change(() => autoWifi = v),
          ),
          const SizedBox(height: 12),
          toggle('防止自动睡眠', '允许熄屏与锁屏', awake, (v) => change(() => awake = v)),
          const SizedBox(height: 12),
          toggle(
            '登录后自动启动',
            taskKnown ? '静默运行到系统托盘' : '无法查询计划任务，保存时保留原设置',
            auto,
            taskKnown ? (v) => change(() => auto = v) : null,
          ),
          const Divider(height: 26, color: border),
          Text('断网或 UU 退出时立即检查，失败后逐步延长重试间隔。', style: txt(12, muted)),
        ],
      ),
    );
    return Scaffold(
      body: loading
          ? const Center(child: CircularProgressIndicator())
          : AbsorbPointer(
              absorbing: saving,
              child: SingleChildScrollView(
                padding: const EdgeInsets.fromLTRB(30, 22, 30, 28),
                child: Center(
                  child: ConstrainedBox(
                    constraints: const BoxConstraints(maxWidth: 1020),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.stretch,
                      children: [
                        Row(
                          children: [
                            Image.asset(
                              'assets/stayon.png',
                              width: 42,
                              height: 42,
                              excludeFromSemantics: true,
                              filterQuality: FilterQuality.medium,
                            ),
                            const SizedBox(width: 12),
                            Text('StayOn', style: txt(23, ink, bold)),
                            const SizedBox(width: 12),
                            Text('v0.1.6', style: txt(12, muted)),
                            const Spacer(),
                            TextButton.icon(
                              onPressed: logs,
                              icon: const Icon(Icons.history_rounded, size: 19),
                              label: const Text('守护记录'),
                            ),
                          ],
                        ),
                        const SizedBox(height: 20),
                        summary(),
                        const SizedBox(height: 18),
                        LayoutBuilder(
                          builder: (context, c) => c.maxWidth >= 650
                              ? IntrinsicHeight(
                                  child: Row(
                                    crossAxisAlignment:
                                        CrossAxisAlignment.stretch,
                                    children: [
                                      Expanded(flex: 11, child: targets),
                                      const SizedBox(width: 16),
                                      Expanded(flex: 10, child: prefs),
                                    ],
                                  ),
                                )
                              : Column(
                                  crossAxisAlignment:
                                      CrossAxisAlignment.stretch,
                                  children: [
                                    targets,
                                    const SizedBox(height: 16),
                                    prefs,
                                  ],
                                ),
                        ),
                        const SizedBox(height: 19),
                        Row(
                          children: [
                            Expanded(
                              child: Text(
                                notice.isNotEmpty
                                    ? notice
                                    : dirty
                                        ? '有未保存的更改'
                                        : live
                                            ? '最小化到任务栏，关闭窗口后守护留在托盘。'
                                            : '配置保存在本机，助手不主动访问外网。',
                                style: txt(
                                  13,
                                  notice.isNotEmpty ? rust : muted,
                                ),
                              ),
                            ),
                            const SizedBox(width: 12),
                            FilledButton.icon(
                              onPressed: save,
                              style: FilledButton.styleFrom(
                                backgroundColor: orange,
                                foregroundColor: ink,
                                padding: const EdgeInsets.symmetric(
                                  vertical: 19,
                                  horizontal: 24,
                                ),
                                shape: RoundedRectangleBorder(
                                  borderRadius: BorderRadius.circular(13),
                                ),
                              ),
                              icon: Icon(
                                saving
                                    ? Icons.more_horiz
                                    : live
                                        ? Icons.check_rounded
                                        : Icons.play_arrow_rounded,
                                size: 21,
                              ),
                              label: Text(
                                saving
                                    ? '正在保存…'
                                    : live && !paused
                                        ? '保存设置'
                                        : '保存并开启守护',
                                style: txt(15, ink, bold),
                              ),
                            ),
                          ],
                        ),
                      ],
                    ),
                  ),
                ),
              ),
            ),
    );
  }
}

class NetworkPicker extends StatefulWidget {
  const NetworkPicker({super.key});
  @override
  State<NetworkPicker> createState() => _NetworkPicker();
}

class _NetworkPicker extends State<NetworkPicker> {
  bool loading = true;
  List<Map> items = [];
  String warning = '';
  @override
  void initState() {
    super.initState();
    load(false);
  }

  Future<void> load(bool scan) async {
    setState(() => loading = true);
    try {
      final data = jsonDecode(await run([scan ? 'scan' : 'list']));
      warning = data['error'] ?? '';
      final seen = <String>{};
      items = (data['list'] as List)
          .cast<Map>()
          .where((n) => seen.add(n['profile'] == '' ? n['name'] : n['profile']))
          .toList();
    } catch (e) {
      warning = '无法读取网络列表，请检查无线网卡和定位权限';
    }
    if (mounted) setState(() => loading = false);
  }

  @override
  Widget build(BuildContext context) => AlertDialog(
        backgroundColor: cream,
        title: Row(
          children: [
            Expanded(child: Text('选择 Wi-Fi', style: txt(20, ink, bold))),
            TextButton.icon(
              onPressed: loading ? null : () => load(true),
              icon: const Icon(Icons.refresh, size: 18),
              label: const Text('刷新'),
            ),
          ],
        ),
        content: SizedBox(
          width: 480,
          height: 405,
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text('点选已保存的网络。新网络请先在 Windows 中连接，再刷新列表。', style: txt(13, muted)),
              if (warning.isNotEmpty && !warning.contains('定位'))
                Text(warning, style: txt(13, rust)),
              if (warning.contains('定位'))
                TextButton(
                  onPressed: () => run(['location']),
                  child: Text(warning + '  ·  打开定位设置', style: txt(13, rust)),
                ),
              const SizedBox(height: 12),
              Expanded(
                child: loading
                    ? const Center(child: CircularProgressIndicator())
                    : items.isEmpty
                        ? const Center(child: Text('暂未找到网络，请打开 Wi-Fi 后刷新'))
                        : ListView.separated(
                            itemCount: items.length,
                            separatorBuilder: (_, i) =>
                                const Divider(height: 1, color: border),
                            itemBuilder: (context, i) {
                              final n = items[i],
                                  saved = n['profile'] != '',
                                  quality = n['quality'] as int;
                              return ListTile(
                                contentPadding: const EdgeInsets.symmetric(
                                  horizontal: 8,
                                ),
                                leading: Icon(
                                  quality < 0
                                      ? Icons.wifi_off
                                      : Icons.wifi_rounded,
                                  color: n['current'] ? rust : muted,
                                ),
                                title:
                                    Text(n['name'], style: txt(15, ink, bold)),
                                subtitle: Text(
                                  n['current']
                                      ? '当前连接'
                                      : quality < 0
                                          ? '已保存 · 暂不在范围内'
                                          : (saved ? '已保存' : '未保存') +
                                              ' · 信号 $quality%',
                                  style: txt(12, muted),
                                ),
                                trailing: Text(
                                  saved ? '选择' : '去连接 ↗',
                                  style: txt(13, rust, bold),
                                ),
                                onTap: () {
                                  if (saved) {
                                    Navigator.pop(context, n);
                                  } else {
                                    run(['settings']);
                                  }
                                },
                              );
                            },
                          ),
              ),
            ],
          ),
        ),
        actions: [
          TextButton(
            onPressed: () => run(['settings']),
            child: const Text('Windows 网络设置'),
          ),
          TextButton(
            onPressed: () => Navigator.pop(context),
            child: const Text('取消'),
          ),
        ],
      );
}
