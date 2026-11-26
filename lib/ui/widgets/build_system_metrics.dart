import 'package:flutter/material.dart';

import '../../core/services/build_system_monitor.dart';
import '../../l10n/app_localizations.dart';

class BuildSystemMetrics extends StatelessWidget {
  const BuildSystemMetrics({required this.monitor, super.key});

  final BuildSystemMonitor monitor;

  @override
  Widget build(BuildContext context) {
    final l10n = context.l10n;
    final colors = Theme.of(context).colorScheme;
    final style = Theme.of(context).textTheme.bodySmall;
    final valueStyle = style?.copyWith(
      fontWeight: FontWeight.w600,
      fontFeatures: const [FontFeature.tabularFigures()],
    );
    return ValueListenableBuilder(
      valueListenable: monitor,
      builder: (context, samples, _) {
        final latest = samples.lastOrNull;
        final temperature = latest?.cpuTemperature;
        return DefaultTextStyle.merge(
          style: style,
          child: Wrap(
            spacing: 20,
            runSpacing: 8,
            crossAxisAlignment: WrapCrossAlignment.center,
            children: [
              _UsageMetric(
                label: l10n.buildMonitorCpu,
                history: samples.map((sample) => sample.cpuPercent).toList(),
                color: colors.primary,
                valueStyle: valueStyle,
              ),
              _UsageMetric(
                label: l10n.buildMonitorMemory,
                history: samples.map((sample) => sample.memoryPercent).toList(),
                color: colors.tertiary,
                valueStyle: valueStyle,
              ),
              Tooltip(
                message: temperature == null
                    ? l10n.buildMonitorTemperatureUnavailable
                    : l10n.buildMonitorCpuTemperature,
                child: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Icon(
                      Icons.thermostat_outlined,
                      size: 17,
                      color: colors.onSurfaceVariant,
                    ),
                    const SizedBox(width: 4),
                    Text(l10n.buildMonitorCpuTemperature),
                    const SizedBox(width: 6),
                    Text(
                      temperature == null ? '—' : '${temperature.round()} °C',
                      style: valueStyle,
                    ),
                  ],
                ),
              ),
            ],
          ),
        );
      },
    );
  }
}

class _UsageMetric extends StatelessWidget {
  const _UsageMetric({
    required this.label,
    required this.history,
    required this.color,
    required this.valueStyle,
  });

  final String label;
  final List<double?> history;
  final Color color;
  final TextStyle? valueStyle;

  @override
  Widget build(BuildContext context) {
    final latest = history.lastOrNull;
    return Row(
      mainAxisSize: MainAxisSize.min,
      children: [
        Text(label),
        const SizedBox(width: 6),
        ConstrainedBox(
          constraints: const BoxConstraints(minWidth: 32),
          child: Text(
            latest == null ? '—' : '${latest.round()}%',
            textAlign: TextAlign.end,
            style: valueStyle,
          ),
        ),
        const SizedBox(width: 8),
        CustomPaint(
          size: const Size(84, 24),
          painter: _UsageChart(
            history: history,
            color: color,
            gridColor: Theme.of(context).colorScheme.outlineVariant,
          ),
        ),
      ],
    );
  }
}

class _UsageChart extends CustomPainter {
  const _UsageChart({
    required this.history,
    required this.color,
    required this.gridColor,
  });

  final List<double?> history;
  final Color color;
  final Color gridColor;

  @override
  void paint(Canvas canvas, Size size) {
    const inset = 2.0;
    final width = size.width - 2 * inset;
    final height = size.height - 2 * inset;
    final gridPaint = Paint()..color = gridColor;
    for (final fraction in [0.0, 0.5, 1.0]) {
      final y = inset + height * fraction;
      canvas.drawLine(Offset(inset, y), Offset(inset + width, y), gridPaint);
    }

    final line = Path();
    Offset? previous;
    for (var i = 0; i < history.length; i++) {
      final value = history[i];
      if (value == null) {
        previous = null;
        continue;
      }
      final samplesAgo = history.length - 1 - i;
      final point = Offset(
        inset +
            width * (1 - samplesAgo / (BuildSystemMonitor.historyLength - 1)),
        inset + height * (1 - value.clamp(0.0, 100.0) / 100),
      );
      if (previous == null) {
        line.moveTo(point.dx, point.dy);
      } else {
        line.lineTo(point.dx, point.dy);
      }
      previous = point;
    }
    canvas.drawPath(
      line,
      Paint()
        ..color = color
        ..style = PaintingStyle.stroke
        ..strokeWidth = 1.5
        ..strokeCap = StrokeCap.round,
    );
    if (previous != null) {
      canvas.drawCircle(previous, 2, Paint()..color = color);
    }
  }

  @override
  bool shouldRepaint(_UsageChart oldDelegate) =>
      history != oldDelegate.history ||
      color != oldDelegate.color ||
      gridColor != oldDelegate.gridColor;
}
