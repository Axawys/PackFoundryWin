import 'package:flutter/material.dart';
import 'package:flutter_localizations/flutter_localizations.dart';

import 'core/services/app_preferences.dart';
import 'core/services/window_chrome.dart';
import 'l10n/app_localizations.dart';
import 'ui/pages/pack_foundry_home_page.dart';
import 'ui/theme/app_theme.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  runApp(const PackFoundryApp());
}

class PackFoundryApp extends StatefulWidget {
  const PackFoundryApp({super.key, this.enableToolchainDiagnostics = true});

  final bool enableToolchainDiagnostics;

  @override
  State<PackFoundryApp> createState() => _PackFoundryAppState();
}

class _PackFoundryAppState extends State<PackFoundryApp> {
  final _preferences = AppPreferences();
  ThemeMode _themeMode = ThemeMode.system;
  AppLocaleMode _localeMode = AppLocaleMode.system;
  bool _showWelcome = false;
  bool _showBuildMonitor = true;
  bool _settingsLoaded = false;
  bool? _darkTitleBar;

  @override
  void initState() {
    super.initState();
    _loadSettings();
  }

  Future<void> _loadSettings() async {
    final settings = await _preferences.load();
    if (!mounted) {
      return;
    }

    setState(() {
      _themeMode = settings.themeMode;
      _localeMode = settings.localeMode;
      _showWelcome = settings.showWelcome;
      _showBuildMonitor = settings.showBuildMonitor;
      _settingsLoaded = true;
    });
  }

  Future<void> _setThemeMode(ThemeMode themeMode) async {
    setState(() {
      _themeMode = themeMode;
    });
    await _preferences.saveThemeMode(themeMode);
  }

  Future<void> _setLocaleMode(AppLocaleMode localeMode) async {
    setState(() {
      _localeMode = localeMode;
    });
    await _preferences.saveLocaleMode(localeMode);
  }

  Future<void> _setShowBuildMonitor(bool showBuildMonitor) async {
    setState(() => _showBuildMonitor = showBuildMonitor);
    await _preferences.saveShowBuildMonitor(showBuildMonitor);
  }

  void _syncTitleBar(bool dark) {
    if (_darkTitleBar == dark) {
      return;
    }
    _darkTitleBar = dark;
    WidgetsBinding.instance.addPostFrameCallback((_) {
      WindowChrome.setDarkTitleBar(dark);
    });
  }

  Future<void> _completeWelcome({required bool hideWelcome}) async {
    await _preferences.saveHideWelcome(hideWelcome);
    if (!mounted) {
      return;
    }

    setState(() {
      _showWelcome = false;
    });
  }

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'PackLatch',
      debugShowCheckedModeBanner: false,
      themeMode: _themeMode,
      locale: _localeMode.locale,
      theme: buildAppTheme(Brightness.light),
      darkTheme: buildAppTheme(Brightness.dark),
      builder: (context, child) {
        _syncTitleBar(Theme.of(context).brightness == Brightness.dark);
        return child!;
      },
      localizationsDelegates: const [
        AppLocalizations.delegate,
        GlobalMaterialLocalizations.delegate,
        GlobalWidgetsLocalizations.delegate,
        GlobalCupertinoLocalizations.delegate,
      ],
      supportedLocales: AppLocalizations.supportedLocales,
      home: PackFoundryHomePage(
        themeMode: _themeMode,
        localeMode: _localeMode,
        showWelcome: _settingsLoaded && _showWelcome,
        showBuildMonitor: _showBuildMonitor,
        onThemeModeChanged: _setThemeMode,
        onLocaleModeChanged: _setLocaleMode,
        onShowBuildMonitorChanged: _setShowBuildMonitor,
        onWelcomeCompleted: _completeWelcome,
        enableToolchainDiagnostics: widget.enableToolchainDiagnostics,
      ),
    );
  }
}
