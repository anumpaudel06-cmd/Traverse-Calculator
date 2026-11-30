import 'dart:convert';
import 'dart:io';
import 'dart:typed_data';

import 'package:file_picker/file_picker.dart';
import 'package:flutter/material.dart';

import 'ctevt_excel_exporter.dart';
import 'ffi_bridge.dart';
import 'models.dart';
import 'step_by_step_page.dart';
import 'traverse_plotter.dart';

void main() {
  WidgetsFlutterBinding.ensureInitialized();
  runApp(const TraverseApp());
}

class TraverseApp extends StatelessWidget {
  const TraverseApp({super.key});

  @override
  Widget build(BuildContext context) {
    return MaterialApp(
      title: 'CTEVT Geomatics Traverse Computation Software',
      debugShowCheckedModeBanner: false,
      theme: ThemeData(
        colorScheme: ColorScheme.fromSeed(seedColor: const Color(0xFF0D47A1)),
        useMaterial3: true,
        inputDecorationTheme: const InputDecorationTheme(
          isDense: true,
          border: OutlineInputBorder(),
          contentPadding: EdgeInsets.symmetric(horizontal: 8, vertical: 8),
        ),
      ),
      home: const TraverseHomePage(),
    );
  }
}

class TraverseHomePage extends StatefulWidget {
  const TraverseHomePage({super.key});

  @override
  State<TraverseHomePage> createState() => _TraverseHomePageState();
}

class _TraverseHomePageState extends State<TraverseHomePage>
    with SingleTickerProviderStateMixin {
  late final TabController _tabController;
  TraverseFfiEngine? _engine;
  String? _engineInitError;

  TraverseProjectModel _project = TraverseProjectModel.createSample();
  TraverseComputationResult? _result;
  String? _currentProjectFile;
  int _formRevision = 0;

  final _projectNameCtrl = TextEditingController();
  final _computedByCtrl = TextEditingController();
  final _checkedByCtrl = TextEditingController();
  final _dateCtrl = TextEditingController();
  final _initBDegCtrl = TextEditingController();
  final _initBMinCtrl = TextEditingController();
  final _initBSecCtrl = TextEditingController();
  final _initECtrl = TextEditingController();
  final _initNCtrl = TextEditingController();
  final _initZCtrl = TextEditingController();
  final _maxAngErrCtrl = TextEditingController();
  final _minPrecCtrl = TextEditingController();

  @override
  void initState() {
    super.initState();
    _tabController = TabController(length: 4, vsync: this);
    try {
      _engine = TraverseFfiEngine();
    } catch (e) {
      _engineInitError =
          'Failed to load native C++17 engine: $e';
    }
    _syncControllersFromProject();
    if (_engine != null) {
      _computeTraverse();
    }
  }

  @override
  void dispose() {
    _tabController.dispose();
    _projectNameCtrl.dispose();
    _computedByCtrl.dispose();
    _checkedByCtrl.dispose();
    _dateCtrl.dispose();
    _initBDegCtrl.dispose();
    _initBMinCtrl.dispose();
    _initBSecCtrl.dispose();
    _initECtrl.dispose();
    _initNCtrl.dispose();
    _initZCtrl.dispose();
    _maxAngErrCtrl.dispose();
    _minPrecCtrl.dispose();
    super.dispose();
  }

  void _syncControllersFromProject() {
    _projectNameCtrl.text = _project.projectName;
    _computedByCtrl.text = _project.computedBy;
    _checkedByCtrl.text = _project.checkedBy;
    _dateCtrl.text = _project.computationDate;
    _initBDegCtrl.text = _project.initBearingDeg;
    _initBMinCtrl.text = _project.initBearingMin;
    _initBSecCtrl.text = _project.initBearingSec;
    _initECtrl.text = _project.initEasting;
    _initNCtrl.text = _project.initNorthing;
    _initZCtrl.text = _project.initElevation;
    _maxAngErrCtrl.text = _project.maxAngularMisclosureSec;
    _minPrecCtrl.text = _project.minRelativePrecision;
  }

  void _syncProjectFromControllers() {
    _project.projectName = _projectNameCtrl.text;
    _project.computedBy = _computedByCtrl.text;
    _project.checkedBy = _checkedByCtrl.text;
    _project.computationDate = _dateCtrl.text;
    _project.initBearingDeg = _initBDegCtrl.text;
    _project.initBearingMin = _initBMinCtrl.text;
    _project.initBearingSec = _initBSecCtrl.text;
    _project.initEasting = _initECtrl.text;
    _project.initNorthing = _initNCtrl.text;
    _project.initElevation = _initZCtrl.text;
    _project.maxAngularMisclosureSec = _maxAngErrCtrl.text;
    _project.minRelativePrecision = _minPrecCtrl.text;
  }

  void _computeTraverse() {
    if (_engine == null) return;
    _syncProjectFromControllers();
    final res = _engine!.compute(_project);
    setState(() {
      _result = res;
    });
  }

  void _showSnack(String message, {bool isError = false}) {
    if (!mounted) return;
    ScaffoldMessenger.of(context).showSnackBar(
      SnackBar(
        content: Text(message),
        backgroundColor: isError ? Colors.red.shade800 : Colors.green.shade800,
      ),
    );
  }

  void _newBlankProject() {
    setState(() {
      _project = TraverseProjectModel();
      _result = null;
      _currentProjectFile = null;
      _formRevision++;
      _syncControllersFromProject();
    });
  }

  void _loadSampleProject() {
    setState(() {
      _project = TraverseProjectModel.createSample();
      _currentProjectFile = null;
      _formRevision++;
      _syncControllersFromProject();
    });
    _computeTraverse();
  }

  Future<void> _saveProject() async {
    _syncProjectFromControllers();
    final bytes = Uint8List.fromList(utf8.encode(_project.toPrettyJson()));
    try {
      if ((Platform.isWindows || Platform.isLinux || Platform.isMacOS) &&
          _currentProjectFile != null) {
        await File(_currentProjectFile!).writeAsBytes(bytes, flush: true);
        _showSnack('Project saved to $_currentProjectFile');
        return;
      }

      final outPath = await FilePicker.platform.saveFile(
        dialogTitle: 'Save Traverse Project',
        fileName: 'traverse_project.json',
        type: Platform.isAndroid ? FileType.any : FileType.custom,
        allowedExtensions: Platform.isAndroid ? null : ['travproj', 'json'],
        bytes: bytes,
      );
      if (outPath == null) return;
      if (Platform.isWindows || Platform.isLinux || Platform.isMacOS) {
        await File(outPath).writeAsBytes(bytes, flush: true);
        setState(() => _currentProjectFile = outPath);
      }
      _showSnack('Project saved successfully');
    } catch (e) {
      _showSnack('Failed to save project: $e', isError: true);
    }
  }

  Future<void> _openProject() async {
    try {
      final picked = await FilePicker.platform.pickFiles(
        dialogTitle: 'Open Traverse Project',
        type: Platform.isAndroid ? FileType.any : FileType.custom,
        allowedExtensions: Platform.isAndroid ? null : ['travproj', 'json'],
        withData: true,
      );
      if (picked == null) return;
      final file = picked.files.single;
      String raw;
      if (file.bytes != null) {
        raw = utf8.decode(file.bytes!);
      } else if (file.path != null) {
        raw = await File(file.path!).readAsString();
      } else {
        return;
      }
      final loaded = TraverseProjectModel.fromJsonString(raw);
      setState(() {
        _project = loaded;
        _currentProjectFile = file.path;
        _formRevision++;
        _syncControllersFromProject();
      });
      _computeTraverse();
      _showSnack('Project loaded');
    } catch (e) {
      _showSnack('Failed to load project: $e', isError: true);
    }
  }

  Future<void> _exportExcel() async {
    _computeTraverse();
    if (_result == null || !_result!.isValid) {
      _showSnack(
        'Cannot export Excel: resolve validation errors first.',
        isError: true,
      );
      return;
    }
    try {
      final bytes = Uint8List.fromList(
        CtevtExcelExporter.buildWorkbookBytes(
          project: _project,
          result: _result!,
        ),
      );
      final outPath = await FilePicker.platform.saveFile(
        dialogTitle: 'Export CTEVT Traverse Computation Form (.xlsx)',
        fileName: 'CTEVT_Traverse_Computation_Form.xlsx',
        type: Platform.isAndroid ? FileType.any : FileType.custom,
        allowedExtensions: Platform.isAndroid ? null : ['xlsx'],
        bytes: bytes,
      );
      if (outPath == null) return;
      if (Platform.isWindows || Platform.isLinux || Platform.isMacOS) {
        await File(outPath).writeAsBytes(bytes, flush: true);
      }
      _showSnack('CTEVT Excel Form exported successfully');
    } catch (e) {
      _showSnack('Excel export failed: $e', isError: true);
    }
  }

  Future<void> _exportCsv() async {
    _computeTraverse();
    if (_result == null || !_result!.isValid) {
      _showSnack(
        'Cannot export CSV: resolve validation errors first.',
        isError: true,
      );
      return;
    }
    try {
      final bytes = Uint8List.fromList(
        CtevtExcelExporter.buildCsvBytes(_result!),
      );
      final outPath = await FilePicker.platform.saveFile(
        dialogTitle: 'Export Traverse Table (.csv)',
        fileName: 'Traverse_Computation.csv',
        type: Platform.isAndroid ? FileType.any : FileType.custom,
        allowedExtensions: Platform.isAndroid ? null : ['csv'],
        bytes: bytes,
      );
      if (outPath == null) return;
      if (Platform.isWindows || Platform.isLinux || Platform.isMacOS) {
        await File(outPath).writeAsBytes(bytes, flush: true);
      }
      _showSnack('CSV exported successfully');
    } catch (e) {
      _showSnack('CSV export failed: $e', isError: true);
    }
  }

  @override
  Widget build(BuildContext context) {
    final validResult = (_result != null && _result!.isValid) ? _result : null;

    return Scaffold(
      appBar: AppBar(
        backgroundColor: const Color(0xFF0D47A1),
        foregroundColor: Colors.white,
        title: const Text(
          'CTEVT Traverse Computation',
          style: TextStyle(fontSize: 16, fontWeight: FontWeight.w600),
        ),
        actions: [
          IconButton(
            tooltip: 'New Blank Project',
            onPressed: _newBlankProject,
            icon: const Icon(Icons.note_add),
          ),
          IconButton(
            tooltip: 'Open Project',
            onPressed: _openProject,
            icon: const Icon(Icons.folder_open),
          ),
          IconButton(
            tooltip: 'Save Project',
            onPressed: _saveProject,
            icon: const Icon(Icons.save),
          ),
          IconButton(
            tooltip: 'Load Sample Traverse',
            onPressed: _loadSampleProject,
            icon: const Icon(Icons.science),
          ),
          IconButton(
            tooltip: 'Export CTEVT Excel (.xlsx)',
            onPressed: _exportExcel,
            icon: const Icon(Icons.table_chart),
          ),
          IconButton(
            tooltip: 'Export CSV',
            onPressed: _exportCsv,
            icon: const Icon(Icons.download),
          ),
          const SizedBox(width: 6),
        ],
        bottom: TabBar(
          controller: _tabController,
          isScrollable: true,
          labelColor: Colors.white,
          unselectedLabelColor: Colors.white70,
          indicatorColor: Colors.amberAccent,
          tabs: const [
            Tab(icon: Icon(Icons.edit_note), text: '1. Observations'),
            Tab(icon: Icon(Icons.grid_on), text: '2. CTEVT Form'),
            Tab(icon: Icon(Icons.calculate), text: '3. 18 Steps'),
            Tab(icon: Icon(Icons.polyline), text: '4. Plot'),
          ],
        ),
      ),
      body: Column(
        children: [
          if (_engineInitError != null)
            _banner(Colors.red.shade900, Colors.white, _engineInitError!),
          if (_result != null && !_result!.isValid)
            _banner(
              Colors.red.shade800,
              Colors.white,
              'Validation Error: ${_result!.errorMessage}',
            ),
          if (validResult != null && validResult.warningMessage.isNotEmpty)
            _banner(
              Colors.amber.shade900,
              Colors.white,
              validResult.warningMessage,
            ),
          Expanded(
            child: TabBarView(
              controller: _tabController,
              children: [
                _buildInputTab(),
                validResult != null
                    ? _buildCtevtFormPreviewTab(validResult)
                    : _emptyPlaceholder('Compute a valid traverse to inspect the CTEVT Form.'),
                validResult != null && _engine != null
                    ? StepByStepCalculationPage(result: validResult, engine: _engine!)
                    : _emptyPlaceholder('Compute a valid traverse to view the 18 numerical steps.'),
                validResult != null
                    ? TraversePlotterWidget(result: validResult)
                    : _emptyPlaceholder('Compute a valid traverse to view the adjusted plot.'),
              ],
            ),
          ),
        ],
      ),
    );
  }

  Widget _banner(Color bg, Color fg, String msg) {
    return Container(
      width: double.infinity,
      color: bg,
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 8),
      child: Row(
        children: [
          Icon(Icons.warning_amber_rounded, color: fg, size: 18),
          const SizedBox(width: 10),
          Expanded(
            child: SelectableText(
              msg,
              style: TextStyle(color: fg, fontWeight: FontWeight.w500, fontSize: 13),
            ),
          ),
        ],
      ),
    );
  }

  Widget _emptyPlaceholder(String text) {
    return Center(
      child: Padding(
        padding: const EdgeInsets.all(24),
        child: Text(text,
            textAlign: TextAlign.center,
            style: const TextStyle(fontSize: 15, color: Colors.black54)),
      ),
    );
  }

  Widget _buildInputTab() {
    return SingleChildScrollView(
      padding: const EdgeInsets.all(14),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  const Text(
                    'Initial Parameters, Conventions & Form Metadata',
                    style: TextStyle(fontSize: 15, fontWeight: FontWeight.bold),
                  ),
                  const SizedBox(height: 12),
                  Wrap(
                    spacing: 12,
                    runSpacing: 12,
                    children: [
                      _fieldBox('Computed By (Optional)', _computedByCtrl, 200),
                      _fieldBox('Checked By (Optional)', _checkedByCtrl, 180),
                      _fieldBox('Date (Optional)', _dateCtrl, 140),
                      _fieldBox('Init Bearing Deg (°)', _initBDegCtrl, 130),
                      _fieldBox('Init Bearing Min (\')', _initBMinCtrl, 130),
                      _fieldBox('Init Bearing Sec (")', _initBSecCtrl, 130),
                      _fieldBox('Initial Easting (m)', _initECtrl, 150),
                      _fieldBox('Initial Northing (m)', _initNCtrl, 150),
                      _fieldBox('Initial Elevation (Opt.)', _initZCtrl, 150),
                    ],
                  ),
                  const SizedBox(height: 14),
                  Wrap(
                    spacing: 12,
                    runSpacing: 12,
                    crossAxisAlignment: WrapCrossAlignment.center,
                    children: [
                      _dropdownBox<AngleType>(
                        label: 'Angle Type',
                        value: _project.angleType,
                        width: 170,
                        items: const [
                          DropdownMenuItem(
                              value: AngleType.interior, child: Text('Interior Angles')),
                          DropdownMenuItem(
                              value: AngleType.exterior, child: Text('Exterior Angles')),
                          DropdownMenuItem(
                              value: AngleType.deflection, child: Text('Deflection Angles')),
                        ],
                        onChanged: (v) => setState(() => _project.angleType = v!),
                      ),
                      _dropdownBox<ObsDirection>(
                        label: 'Angle Observation',
                        value: _project.obsDirection,
                        width: 185,
                        items: const [
                          DropdownMenuItem(
                              value: ObsDirection.clockwise,
                              child: Text('Clockwise (Right)')),
                          DropdownMenuItem(
                              value: ObsDirection.anticlockwise,
                              child: Text('Anticlockwise (Left)')),
                        ],
                        onChanged: (v) => setState(() => _project.obsDirection = v!),
                      ),
                      _dropdownBox<TraverseDirection>(
                        label: 'Traverse Direction',
                        value: _project.traverseDirection,
                        width: 185,
                        items: const [
                          DropdownMenuItem(
                              value: TraverseDirection.clockwise,
                              child: Text('Clockwise Traverse')),
                          DropdownMenuItem(
                              value: TraverseDirection.anticlockwise,
                              child: Text('Anticlockwise Traverse')),
                        ],
                        onChanged: (v) => setState(() => _project.traverseDirection = v!),
                      ),
                      _dropdownBox<AdjustmentMethod>(
                        label: 'Adjustment Rule',
                        value: _project.adjustmentMethod,
                        width: 170,
                        items: const [
                          DropdownMenuItem(
                              value: AdjustmentMethod.bowditch,
                              child: Text('Bowditch Rule')),
                          DropdownMenuItem(
                              value: AdjustmentMethod.transit,
                              child: Text('Transit Rule')),
                        ],
                        onChanged: (v) => setState(() => _project.adjustmentMethod = v!),
                      ),
                      _dropdownBox<int>(
                        label: 'Display Decimals',
                        value: _project.decimalPlaces,
                        width: 150,
                        items: const [
                          DropdownMenuItem(value: 3, child: Text('3 Decimals (0.000)')),
                          DropdownMenuItem(value: 4, child: Text('4 Decimals (0.0000)')),
                          DropdownMenuItem(value: 5, child: Text('5 Decimals')),
                          DropdownMenuItem(value: 6, child: Text('6 Decimals')),
                        ],
                        onChanged: (v) => setState(() => _project.decimalPlaces = v!),
                      ),
                      _fieldBox('Max Ang. Err (")', _maxAngErrCtrl, 130),
                      _fieldBox('Min Rel. Prec. (1:X)', _minPrecCtrl, 145),
                    ],
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 14),
          Card(
            child: Padding(
              padding: const EdgeInsets.all(14),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Wrap(
                    spacing: 10,
                    runSpacing: 8,
                    crossAxisAlignment: WrapCrossAlignment.center,
                    children: [
                      const Text(
                        'Station Observations (Separate Degrees, Minutes, Seconds)',
                        style: TextStyle(fontSize: 15, fontWeight: FontWeight.bold),
                      ),
                      OutlinedButton.icon(
                        onPressed: () {
                          setState(() {
                            _project.stations.add(StationInputModel());
                          });
                        },
                        icon: const Icon(Icons.add, size: 18),
                        label: const Text('Add Station'),
                      ),
                      FilledButton.icon(
                        onPressed: _computeTraverse,
                        icon: const Icon(Icons.play_arrow, size: 18),
                        label: const Text('Compute Traverse'),
                      ),
                      FilledButton.icon(
                        style: FilledButton.styleFrom(
                          backgroundColor: const Color(0xFF2E7D32),
                        ),
                        onPressed: _exportExcel,
                        icon: const Icon(Icons.table_chart, size: 18),
                        label: const Text('Export CTEVT Excel'),
                      ),
                    ],
                  ),
                  const SizedBox(height: 10),
                  SingleChildScrollView(
                    scrollDirection: Axis.horizontal,
                    child: DataTable(
                      columnSpacing: 10,
                      headingRowHeight: 40,
                      dataRowMinHeight: 46,
                      dataRowMaxHeight: 52,
                      columns: [
                        const DataColumn(label: Text('S.N')),
                        const DataColumn(label: Text('Station')),
                        const DataColumn(label: Text('Deg (°)')),
                        const DataColumn(label: Text('Min (\')')),
                        const DataColumn(label: Text('Sec (")')),
                        if (_project.angleType == AngleType.deflection)
                          const DataColumn(label: Text('Dir (R/L)')),
                        const DataColumn(label: Text('Distance (m)')),
                        const DataColumn(label: Text('Elevation (Opt.)')),
                        const DataColumn(label: Text('Remarks (Opt.)')),
                        const DataColumn(label: Text('')),
                      ],
                      rows: List.generate(_project.stations.length, (i) {
                        final st = _project.stations[i];
                        final kTag = '${_formRevision}_${i}_${_project.stations.length}';
                        return DataRow(
                          cells: [
                            DataCell(Text('${i + 1}')),
                            DataCell(_cellInput(
                              key: ValueKey('stn_$kTag'),
                              initial: st.stationName,
                              width: 80,
                              onChanged: (v) => st.stationName = v,
                            )),
                            DataCell(_cellInput(
                              key: ValueKey('deg_$kTag'),
                              initial: st.angleDeg,
                              width: 66,
                              onChanged: (v) => st.angleDeg = v,
                            )),
                            DataCell(_cellInput(
                              key: ValueKey('min_$kTag'),
                              initial: st.angleMin,
                              width: 60,
                              onChanged: (v) => st.angleMin = v,
                            )),
                            DataCell(_cellInput(
                              key: ValueKey('sec_$kTag'),
                              initial: st.angleSec,
                              width: 72,
                              onChanged: (v) => st.angleSec = v,
                            )),
                            if (_project.angleType == AngleType.deflection)
                              DataCell(
                                DropdownButton<int>(
                                  value: st.deflectionDir,
                                  underline: const SizedBox.shrink(),
                                  items: const [
                                    DropdownMenuItem(value: 1, child: Text('R (+)')),
                                    DropdownMenuItem(value: -1, child: Text('L (-)')),
                                  ],
                                  onChanged: (v) =>
                                      setState(() => st.deflectionDir = v ?? 1),
                                ),
                              ),
                            DataCell(_cellInput(
                              key: ValueKey('dist_$kTag'),
                              initial: st.distance,
                              width: 95,
                              onChanged: (v) => st.distance = v,
                            )),
                            DataCell(_cellInput(
                              key: ValueKey('elev_$kTag'),
                              initial: st.elevation,
                              width: 95,
                              onChanged: (v) => st.elevation = v,
                            )),
                            DataCell(_cellInput(
                              key: ValueKey('rem_$kTag'),
                              initial: st.remarks,
                              width: 140,
                              onChanged: (v) => st.remarks = v,
                            )),
                            DataCell(
                              IconButton(
                                tooltip: 'Remove Station',
                                icon: const Icon(Icons.delete_outline,
                                    color: Colors.red, size: 20),
                                onPressed: _project.stations.length <= 3
                                    ? null
                                    : () {
                                        setState(() {
                                          _project.stations.removeAt(i);
                                        });
                                      },
                              ),
                            ),
                          ],
                        );
                      }),
                    ),
                  ),
                ],
              ),
            ),
          ),
          if (_result != null && _result!.isValid) ...[
            const SizedBox(height: 14),
            _buildQuickSummaryBar(_result!),
          ],
        ],
      ),
    );
  }

  Widget _buildQuickSummaryBar(TraverseComputationResult r) {
    final p = r.decimalPlaces;
    return Card(
      color: const Color(0xFFE8F5E9),
      child: Padding(
        padding: const EdgeInsets.all(14),
        child: Wrap(
          spacing: 24,
          runSpacing: 8,
          children: [
            _metric('Angular Misclosure', '${r.angularMisclosureSec.toStringAsFixed(2)}"'),
            _metric('Total Distance', '${r.totalDistance.toStringAsFixed(p)} m'),
            _metric('Linear Misclosure', '${r.linearMisclosure.toStringAsFixed(4)} m'),
            _metric(
              'Relative Precision',
              r.isExactClosure
                  ? 'Exact'
                  : '1 : ${r.relativePrecisionDenom.toStringAsFixed(0)}',
            ),
            _metric('Σ Corrected ΔE', '${r.sumDispAdjDeltaE.toStringAsFixed(p)} m'),
            _metric('Σ Corrected ΔN', '${r.sumDispAdjDeltaN.toStringAsFixed(p)} m'),
            _metric('Area (m²)', '${r.areaSqM.toStringAsFixed(3)} m²'),
            _metric('Area (ha)', '${r.areaHectares.toStringAsFixed(5)} ha'),
          ],
        ),
      ),
    );
  }

  Widget _metric(String label, String value) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      mainAxisSize: MainAxisSize.min,
      children: [
        Text(label, style: const TextStyle(fontSize: 11, color: Colors.black54)),
        Text(value,
            style: const TextStyle(fontSize: 14, fontWeight: FontWeight.bold)),
      ],
    );
  }

  Widget _buildCtevtFormPreviewTab(TraverseComputationResult r) {
    final p = r.decimalPlaces;
    String fmtSigned(double v) =>
        v >= 0 ? '+${v.toStringAsFixed(p)}' : v.toStringAsFixed(p);

    return SingleChildScrollView(
      padding: const EdgeInsets.all(16),
      child: Card(
        elevation: 2,
        child: Padding(
          padding: const EdgeInsets.all(18),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              const Align(
                alignment: Alignment.centerRight,
                child: Text(
                  'For Academic Purpose Only',
                  style: TextStyle(fontStyle: FontStyle.italic, fontSize: 11),
                ),
              ),
              const SizedBox(height: 4),
              const Text(
                'Council for Technical Education and Vocational Training (CTEVT)',
                textAlign: TextAlign.center,
                style: TextStyle(fontWeight: FontWeight.bold, fontSize: 15),
              ),
              const Text(
                'NARAYANI POLYTECHNIC INSTITUTE',
                textAlign: TextAlign.center,
                style: TextStyle(fontWeight: FontWeight.bold, fontSize: 18),
              ),
              const Text(
                'Bharatpur-10,Chitwan',
                textAlign: TextAlign.center,
                style: TextStyle(fontWeight: FontWeight.w600, fontSize: 13),
              ),
              const Text(
                ' Traverse Computation Form',
                textAlign: TextAlign.center,
                style: TextStyle(fontWeight: FontWeight.bold, fontSize: 14),
              ),
              const SizedBox(height: 10),
              Row(
                mainAxisAlignment: MainAxisAlignment.spaceBetween,
                children: [
                  Expanded(
                    child: Text(
                      _project.computedBy.trim().isEmpty
                          ? 'Computed By:…..................................................'
                          : 'Computed By: ${_project.computedBy.trim()}',
                      style: const TextStyle(fontWeight: FontWeight.w600),
                    ),
                  ),
                  Text(
                    _project.computationDate.trim().isEmpty
                        ? 'Date:…................................'
                        : 'Date: ${_project.computationDate.trim()}',
                    style: const TextStyle(fontWeight: FontWeight.w600),
                  ),
                ],
              ),
              const SizedBox(height: 12),
              SingleChildScrollView(
                scrollDirection: Axis.horizontal,
                child: DataTable(
                  border: TableBorder.all(color: Colors.black54, width: 0.8),
                  headingRowColor:
                      WidgetStateProperty.all(const Color(0xFFF2F2F2)),
                  columnSpacing: 16,
                  columns: const [
                    DataColumn(label: Text('S.N')),
                    DataColumn(label: Text('STATION')),
                    DataColumn(label: Text('CORRECTED\nANGLES \n(DMS)')),
                    DataColumn(label: Text('LINE')),
                    DataColumn(label: Text('BEARING\n(ß)\n(DMS)')),
                    DataColumn(label: Text('DISTANCE\n(d) IN \nMETER')),
                    DataColumn(label: Text('ΔE=dSinß\n(m)')),
                    DataColumn(label: Text('Corrected ΔE\n(m)')),
                    DataColumn(label: Text('ΔN=dCosß\n(m)')),
                    DataColumn(label: Text('Corrected ΔN\n(m)')),
                    DataColumn(label: Text('Easting')),
                    DataColumn(label: Text('Northing')),
                    DataColumn(label: Text('Elevation\n(z)')),
                  ],
                  rows: [
                    ...r.stations.map(
                      (s) => DataRow(cells: [
                        DataCell(Text('${s.index + 1}')),
                        DataCell(Text(s.stationName)),
                        DataCell(Text(s.corrAngleDms)),
                        DataCell(Text(s.lineName)),
                        DataCell(Text(s.bearingDms)),
                        DataCell(Text(s.distance.toStringAsFixed(p))),
                        DataCell(Text(fmtSigned(s.deltaERaw))),
                        DataCell(Text(fmtSigned(s.dispAdjDeltaE))),
                        DataCell(Text(fmtSigned(s.deltaNRaw))),
                        DataCell(Text(fmtSigned(s.dispAdjDeltaN))),
                        DataCell(Text(s.dispEasting.toStringAsFixed(p))),
                        DataCell(Text(s.dispNorthing.toStringAsFixed(p))),
                        DataCell(Text(s.elevation != null
                            ? s.elevation!.toStringAsFixed(p)
                            : '')),
                      ]),
                    ),
                    DataRow(cells: [
                      DataCell(Text('${r.stations.length + 1}')),
                      DataCell(Text(r.stations.first.stationName)),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      const DataCell(Text('')),
                      DataCell(Text(r.dispClosingEasting.toStringAsFixed(p))),
                      DataCell(Text(r.dispClosingNorthing.toStringAsFixed(p))),
                      DataCell(Text(r.stations.first.elevation != null
                          ? r.stations.first.elevation!.toStringAsFixed(p)
                          : '')),
                    ]),
                  ],
                ),
              ),
              const SizedBox(height: 20),
              Row(
                mainAxisAlignment: MainAxisAlignment.spaceBetween,
                children: [
                  Text(
                    _project.checkedBy.trim().isEmpty
                        ? 'Checked By: '
                        : 'Checked By: ${_project.checkedBy.trim()}',
                    style: const TextStyle(fontWeight: FontWeight.w600),
                  ),
                  const Text(
                    'Signature:',
                    style: TextStyle(fontWeight: FontWeight.w600),
                  ),
                ],
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _fieldBox(String label, TextEditingController ctrl, double width) {
    return SizedBox(
      width: width,
      child: TextField(
        controller: ctrl,
        decoration: InputDecoration(labelText: label),
      ),
    );
  }

  Widget _dropdownBox<T>({
    required String label,
    required T value,
    required double width,
    required List<DropdownMenuItem<T>> items,
    required ValueChanged<T?> onChanged,
  }) {
    return SizedBox(
      width: width,
      child: InputDecorator(
        decoration: InputDecoration(labelText: label),
        child: DropdownButtonHideUnderline(
          child: DropdownButton<T>(
            value: value,
            isDense: true,
            isExpanded: true,
            items: items,
            onChanged: onChanged,
          ),
        ),
      ),
    );
  }

  Widget _cellInput({
    required Key key,
    required String initial,
    required double width,
    required ValueChanged<String> onChanged,
  }) {
    return SizedBox(
      width: width,
      child: TextFormField(
        key: key,
        initialValue: initial,
        onChanged: onChanged,
        decoration: const InputDecoration(
          isDense: true,
          contentPadding: EdgeInsets.symmetric(horizontal: 6, vertical: 6),
        ),
      ),
    );
  }
}