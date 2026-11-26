import 'dart:async';

import 'package:flutter/foundation.dart';
import 'package:flutter/services.dart';

class BuildSystemSample {
  const BuildSystemSample({
    this.cpuPercent,
    this.memoryPercent,
    this.cpuTemperature,
  });

  final double? cpuPercent;
  final double? memoryPercent;
  final double? cpuTemperature;
}

class BuildSystemMonitor extends ValueNotifier<List<BuildSystemSample>> {
  BuildSystemMonitor() : super(const []);

  static const historyLength = 60;
  static const _channel = MethodChannel('packfoundry/system_monitor');
  static const _sampleInterval = Duration(seconds: 1);

  Timer? _timer;
  bool _sampling = false;

  void setActive(bool active) {
    if (active == (_timer != null)) {
      return;
    }
    if (active) {
      final timer = Timer.periodic(_sampleInterval, _sample);
      _timer = timer;
      unawaited(_sample(timer));
    } else {
      _stopSampling();
      value = const [];
    }
  }

  Future<void> _sample(Timer timer) async {
    if (_sampling) {
      return;
    }
    _sampling = true;
    try {
      final readings = await _channel.invokeMapMethod<String, num>('sample');
      if (_timer != timer) {
        return;
      }
      final history = value;
      value = List.unmodifiable([
        ...history.skip(history.length == historyLength ? 1 : 0),
        BuildSystemSample(
          cpuPercent: readings?['cpuPercent']?.toDouble(),
          memoryPercent: readings?['memoryPercent']?.toDouble(),
          cpuTemperature: readings?['cpuTemperature']?.toDouble(),
        ),
      ]);
    } on MissingPluginException {
      // The native runner is unavailable in widget tests.
    } on PlatformException {
      // Build execution is independent of telemetry.
    } finally {
      _sampling = false;
    }
  }

  void _stopSampling() {
    if (_timer == null) {
      return;
    }
    _timer!.cancel();
    _timer = null;
    unawaited(_stopNativeSampling());
  }

  Future<void> _stopNativeSampling() async {
    try {
      await _channel.invokeMethod<void>('stop');
    } on MissingPluginException {
      // No native session to stop.
    } on PlatformException {
      // The native runner also closes the session when the window exits.
    }
  }

  @override
  void dispose() {
    _stopSampling();
    super.dispose();
  }
}
