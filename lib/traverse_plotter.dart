import 'dart:math' as math;
import 'package:flutter/material.dart';

import 'models.dart';

class TraversePlotterWidget extends StatelessWidget {
  final TraverseComputationResult result;

  const TraversePlotterWidget({super.key, required this.result});

  @override
  Widget build(BuildContext context) {
    return Column(
      children: [
        Container(
          padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
          color: const Color(0xFFF1F5F9),
          child: Row(
            children: [
              const Icon(Icons.map_outlined, size: 18, color: Color(0xFF0D47A1)),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  'Adjusted Closed Traverse Plot  |  '
                  'Perimeter: ${result.totalDistance.toStringAsFixed(result.decimalPlaces)} m  |  '
                  'Area: ${result.areaSqM.toStringAsFixed(3)} m² (${result.areaHectares.toStringAsFixed(4)} ha)  |  '
                  'Direction: ${result.detectedClockwise ? "Clockwise" : "Anticlockwise"}',
                  style: const TextStyle(fontWeight: FontWeight.w600, fontSize: 13),
                  overflow: TextOverflow.ellipsis,
                ),
              ),
              const SizedBox(width: 8),
              const Text(
                'Pinch/Scroll to zoom • Drag to pan',
                style: TextStyle(fontSize: 12, color: Colors.black54),
              ),
            ],
          ),
        ),
        Expanded(
          child: InteractiveViewer(
            minScale: 0.5,
            maxScale: 8.0,
            boundaryMargin: const EdgeInsets.all(200),
            child: LayoutBuilder(
              builder: (context, constraints) {
                return CustomPaint(
                  size: Size(constraints.maxWidth, constraints.maxHeight),
                  painter: _TraverseCanvasPainter(result),
                );
              },
            ),
          ),
        ),
      ],
    );
  }
}

class _TraverseCanvasPainter extends CustomPainter {
  final TraverseComputationResult result;

  _TraverseCanvasPainter(this.result);

  @override
  void paint(Canvas canvas, Size size) {
    final stns = result.stations;
    if (stns.length < 3) return;

    canvas.drawRect(Offset.zero & size, Paint()..color = Colors.white);

    double minE = stns.first.eastingRaw, maxE = stns.first.eastingRaw;
    double minN = stns.first.northingRaw, maxN = stns.first.northingRaw;
    for (final s in stns) {
      minE = math.min(minE, s.eastingRaw);
      maxE = math.max(maxE, s.eastingRaw);
      minN = math.min(minN, s.northingRaw);
      maxN = math.max(maxN, s.northingRaw);
    }

    final spanE = math.max(1.0, maxE - minE);
    final spanN = math.max(1.0, maxN - minN);

    const margin = 70.0;
    final drawW = math.max(80.0, size.width - margin * 2);
    final drawH = math.max(80.0, size.height - margin * 2);
    final scale = math.min(drawW / spanE, drawH / spanN);

    final offsetX = margin + (drawW - spanE * scale) / 2.0;
    final offsetY = margin + (drawH - spanN * scale) / 2.0;

    Offset toScreen(double e, double n) {
      final x = offsetX + (e - minE) * scale;
      final y = size.height - (offsetY + (n - minN) * scale);
      return Offset(x, y);
    }

    final gridPaint = Paint()
      ..color = const Color(0xFFE2E8F0)
      ..strokeWidth = 1.0;
    const gridSteps = 6;
    for (int i = 0; i <= gridSteps; i++) {
      final eVal = minE + spanE * (i / gridSteps);
      final nVal = minN + spanN * (i / gridSteps);
      final pX = toScreen(eVal, minN).dx;
      final pY = toScreen(minE, nVal).dy;

      canvas.drawLine(Offset(pX, 30), Offset(pX, size.height - 30), gridPaint);
      canvas.drawLine(Offset(40, pY), Offset(size.width - 30, pY), gridPaint);

      _drawText(
        canvas,
        'E ${eVal.toStringAsFixed(1)}',
        Offset(pX - 24, size.height - 24),
        const TextStyle(fontSize: 10, color: Colors.black54),
      );
      _drawText(
        canvas,
        'N ${nVal.toStringAsFixed(1)}',
        Offset(6, pY - 6),
        const TextStyle(fontSize: 10, color: Colors.black54),
      );
    }

    final polyPath = Path();
    for (int i = 0; i < stns.length; i++) {
      final pt = toScreen(stns[i].eastingRaw, stns[i].northingRaw);
      if (i == 0) {
        polyPath.moveTo(pt.dx, pt.dy);
      } else {
        polyPath.lineTo(pt.dx, pt.dy);
      }
    }
    polyPath.close();

    canvas.drawPath(
      polyPath,
      Paint()
        ..color = const Color(0x1A1976D2)
        ..style = PaintingStyle.fill,
    );

    final linePaint = Paint()
      ..color = const Color(0xFF0D47A1)
      ..strokeWidth = 2.2
      ..style = PaintingStyle.stroke;
    canvas.drawPath(polyPath, linePaint);

    for (int i = 0; i < stns.length; i++) {
      final s = stns[i];
      final next = stns[(i + 1) % stns.length];
      final p1 = toScreen(s.eastingRaw, s.northingRaw);
      final p2 = toScreen(next.eastingRaw, next.northingRaw);
      final mid = Offset((p1.dx + p2.dx) / 2, (p1.dy + p2.dy) / 2);

      final angle = math.atan2(p2.dy - p1.dy, p2.dx - p1.dx);
      const arrowLen = 9.0;
      canvas.drawLine(
        mid,
        Offset(mid.dx - arrowLen * math.cos(angle - 0.45),
            mid.dy - arrowLen * math.sin(angle - 0.45)),
        linePaint,
      );
      canvas.drawLine(
        mid,
        Offset(mid.dx - arrowLen * math.cos(angle + 0.45),
            mid.dy - arrowLen * math.sin(angle + 0.45)),
        linePaint,
      );

      _drawText(
        canvas,
        '${s.bearingDms}\n${s.distance.toStringAsFixed(result.decimalPlaces)} m',
        Offset(mid.dx + 6, mid.dy - 14),
        const TextStyle(
          fontSize: 10,
          color: Color(0xFF1E293B),
          backgroundColor: Color(0xCCFFFFFF),
        ),
      );
    }

    final fillDot = Paint()..color = const Color(0xFFD32F2F);
    final ringDot = Paint()
      ..color = Colors.white
      ..style = PaintingStyle.stroke
      ..strokeWidth = 2.0;

    for (final s in stns) {
      final pt = toScreen(s.eastingRaw, s.northingRaw);
      canvas.drawCircle(pt, 6.0, fillDot);
      canvas.drawCircle(pt, 6.0, ringDot);

      _drawText(
        canvas,
        '${s.stationName} (${s.dispEasting.toStringAsFixed(result.decimalPlaces)}, '
        '${s.dispNorthing.toStringAsFixed(result.decimalPlaces)})',
        Offset(pt.dx + 9, pt.dy - 18),
        const TextStyle(
          fontSize: 11,
          fontWeight: FontWeight.bold,
          color: Color(0xFFB71C1C),
          backgroundColor: Color(0xE6FFFFFF),
        ),
      );
    }

    final naCenter = Offset(size.width - 42, 56);
    final naPaint = Paint()
      ..color = const Color(0xFF0F172A)
      ..strokeWidth = 2.0;
    canvas.drawLine(Offset(naCenter.dx, naCenter.dy + 22),
        Offset(naCenter.dx, naCenter.dy - 18), naPaint);
    canvas.drawLine(Offset(naCenter.dx, naCenter.dy - 18),
        Offset(naCenter.dx - 7, naCenter.dy - 5), naPaint);
    canvas.drawLine(Offset(naCenter.dx, naCenter.dy - 18),
        Offset(naCenter.dx + 7, naCenter.dy - 5), naPaint);
    _drawText(
      canvas,
      'N',
      Offset(naCenter.dx - 5, naCenter.dy - 36),
      const TextStyle(fontSize: 14, fontWeight: FontWeight.bold, color: Colors.black),
    );
  }

  void _drawText(Canvas canvas, String text, Offset offset, TextStyle style) {
    final tp = TextPainter(
      text: TextSpan(text: text, style: style),
      textDirection: TextDirection.ltr,
    )..layout();
    tp.paint(canvas, offset);
  }

  @override
  bool shouldRepaint(covariant _TraverseCanvasPainter oldDelegate) =>
      oldDelegate.result != result;
}