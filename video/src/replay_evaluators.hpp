#pragma once

namespace video::performance {

std::unique_ptr<VideoEvaluator> makeModuleEvaluator(StyledModule* module) {
	if (auto* m = dynamic_cast<Ascend*>(module))
		return std::make_unique<ModuleEvaluator<AscendState>>(m);

#ifdef SC_COMBINED
	if (auto* m = dynamic_cast<strangepact::StrangePact*>(module))
		return std::make_unique<StrangePactEvaluator>(m);
#endif
	if (auto* m = dynamic_cast<particleRack::Glitch*>(module))
		return std::make_unique<ModuleEvaluator<particleRack::GlitchState>>(m);
	if (auto* m = dynamic_cast<FlowField*>(module))
		return std::make_unique<ModuleEvaluator<FlowFieldState>>(m);
	if (auto* m = dynamic_cast<VideoQuantizer*>(module))
		return std::make_unique<ModuleEvaluator<VideoQuantizerState>>(m);
	if (auto* m = dynamic_cast<TileSampler*>(module))
		return std::make_unique<ModuleEvaluator<TileSamplerState>>(m);
	if (auto* m = dynamic_cast<Islands*>(module))
		return std::make_unique<ModuleEvaluator<IslandsState>>(m);
	if (auto* m = dynamic_cast<Relief*>(module))
		return std::make_unique<ModuleEvaluator<ReliefState>>(m);
	if (auto* m = dynamic_cast<ReactionDiffusion*>(module))
		return std::make_unique<ModuleEvaluator<ReactionDiffusionState>>(m);
	if (auto* m = dynamic_cast<Scatter*>(module))
		return std::make_unique<ModuleEvaluator<ScatterState>>(m);
	if (auto* m = dynamic_cast<FieldOscillator*>(module))
		return std::make_unique<ModuleEvaluator<FieldOscillatorState>>(m);
	if (auto* m = dynamic_cast<Coordinates*>(module))
		return std::make_unique<ModuleEvaluator<VideoGeneratorState<Coordinates>>>(m);
	if (auto* m = dynamic_cast<ColorSynth*>(module))
		return std::make_unique<ModuleEvaluator<VideoGeneratorState<ColorSynth>>>(m);
	if (auto* m = dynamic_cast<DistanceField*>(module))
		return std::make_unique<ModuleEvaluator<VideoGeneratorState<DistanceField>>>(m);
	if (auto* m = dynamic_cast<SdfBoolean*>(module))
		return std::make_unique<ModuleEvaluator<VideoGeneratorState<SdfBoolean>>>(m);
	if (auto* m = dynamic_cast<Noise*>(module))
		return std::make_unique<ModuleEvaluator<VideoGeneratorState<Noise>>>(m);
	if (auto* m = dynamic_cast<InterferenceField*>(module))
		return std::make_unique<ModuleEvaluator<VideoGeneratorState<InterferenceField>>>(m);
	if (auto* m = dynamic_cast<TimeField*>(module))
		return std::make_unique<ModuleEvaluator<StudioState<TimeField>>>(m);
	if (auto* m = dynamic_cast<Filter*>(module))
		return std::make_unique<ModuleEvaluator<StudioState<Filter>>>(m);
	if (auto* m = dynamic_cast<Composite*>(module))
		return std::make_unique<ModuleEvaluator<StudioState<Composite>>>(m);
	if (auto* m = dynamic_cast<Warp*>(module))
		return std::make_unique<ModuleEvaluator<WarpState>>(m);
	if (auto* m = dynamic_cast<DistanceTransform*>(module))
		return std::make_unique<ModuleEvaluator<DistanceTransformState>>(m);
	if (auto* m = dynamic_cast<Pixelate*>(module))
		return std::make_unique<ModuleEvaluator<PixelateState>>(m);
	if (auto* m = dynamic_cast<AnalogScope*>(module))
		return std::make_unique<ModuleEvaluator<AnalogScopeState>>(m);
	if (auto* m = dynamic_cast<VectorScope*>(module))
		return std::make_unique<ModuleEvaluator<VectorScopeState>>(m);
	if (auto* m = dynamic_cast<TransferFunction*>(module))
		return std::make_unique<ModuleEvaluator<TransferFunctionState>>(m);
	if (auto* m = dynamic_cast<BucketRot*>(module))
		return std::make_unique<ModuleEvaluator<BucketRotState>>(m);
	if (auto* m = dynamic_cast<GridRot*>(module))
		return std::make_unique<ModuleEvaluator<GridRotState>>(m);
	if (auto* m = dynamic_cast<CrtSim*>(module))
		return std::make_unique<ModuleEvaluator<CrtSimState>>(m);
	if (auto* m = dynamic_cast<BrokenFm*>(module))
		return std::make_unique<ModuleEvaluator<BrokenFmState>>(m);
	if (auto* m = dynamic_cast<RasterRupture*>(module))
		return std::make_unique<ModuleEvaluator<RasterRuptureState>>(m);
	if (auto* m = dynamic_cast<LumaDrive*>(module))
		return std::make_unique<ModuleEvaluator<LumaDriveState>>(m);
	if (auto* m = dynamic_cast<VectorShape*>(module))
		return std::make_unique<ModuleEvaluator<VectorShapeState>>(m);
	if (auto* m = dynamic_cast<VectorSvg*>(module))
		return std::make_unique<ModuleEvaluator<VectorSvgState>>(m);
	if (auto* m = dynamic_cast<VectorMotion*>(module))
		return std::make_unique<ModuleEvaluator<VectorMotionState>>(m);
	if (auto* m = dynamic_cast<VectorArray*>(module))
		return std::make_unique<ModuleEvaluator<VectorArrayState>>(m);
	if (auto* m = dynamic_cast<VectorMerge*>(module))
		return std::make_unique<ModuleEvaluator<VectorMergeState>>(m);
	if (auto* m = dynamic_cast<VectorSelect*>(module))
		return std::make_unique<ModuleEvaluator<VectorSelectState>>(m);
	if (auto* m = dynamic_cast<VectorTransform*>(module))
		return std::make_unique<ModuleEvaluator<VectorTransformState>>(m);
	if (auto* m = dynamic_cast<VectorStyle*>(module))
		return std::make_unique<ModuleEvaluator<VectorStyleState>>(m);
	if (auto* m = dynamic_cast<SdfToVec*>(module))
		return std::make_unique<ModuleEvaluator<SdfToVecState>>(m);
	if (auto* m = dynamic_cast<VectorRender*>(module))
		return std::make_unique<ModuleEvaluator<VectorRenderState>>(m);
	if (auto* m = dynamic_cast<VectorText*>(module))
		return std::make_unique<ModuleEvaluator<VectorTextState>>(m);
	if (auto* m = dynamic_cast<Media*>(module))
		return std::make_unique<ModuleEvaluator<MediaState>>(m);
	if (auto* m = dynamic_cast<VideoReceive*>(module))
		return std::make_unique<ModuleEvaluator<SharingState<false>>>(m);
	if (auto* m = dynamic_cast<Splice*>(module))
		return std::make_unique<ModuleEvaluator<SpliceState>>(m);
	if (auto* m = dynamic_cast<ShaderRite*>(module))
		return std::make_unique<ModuleEvaluator<ShaderRiteState>>(m);
	return {};
}

} // namespace video::performance
