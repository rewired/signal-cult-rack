#include "media_decode.hpp"
#include "media_ffmpeg.hpp"

#ifdef _WIN32
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wincodec.h>
#else
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_MAX_DIMENSIONS 4096
#include <stb_image.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>

#include <nanosvg.h>
#define NANOSVGRAST_IMPLEMENTATION
#include <nanosvgrast.h>

namespace video {
namespace {

#ifdef _WIN32
template <typename T>
struct ComRelease {
	void operator()(T* object) const { object->Release(); }
};

template <typename T>
class ComPtr : public std::unique_ptr<T, ComRelease<T>> {
	T* pending = nullptr;

public:
	// Call after invoking an API that writes an out parameter.
	HRESULT receive(HRESULT result) {
		this->reset(pending);
		pending = nullptr;
		return result;
	}

	T** out() { return &pending; }
};

bool validSize(UINT width, UINT height) {
	return width > 0 && height > 0 && width <= dimensionLimit && height <= dimensionLimit;
}
#endif

std::shared_ptr<MediaPixels> allocate(Size size, MediaPixels::Format format) {
	auto pixels = std::make_shared<MediaPixels>();
	pixels->size = size;
	pixels->format = format;
	pixels->bytes.resize(static_cast<size_t>(size.width) * size.height * pixels->bytesPerPixel());
	return pixels;
}

void flipRows(MediaPixels& image) {
	const int stride = image.size.width * image.bytesPerPixel();
	for (int y = 0; y < image.size.height / 2; ++y) {
		auto row = image.bytes.begin() + y * stride;
		auto opposite = image.bytes.begin() + (image.size.height - 1 - y) * stride;
		std::swap_ranges(row, row + stride, opposite);
	}
}

std::shared_ptr<MediaPixels> loadSvg(const std::filesystem::path& path, std::string& error) {
	std::error_code sizeEc;
	const auto fileBytes = std::filesystem::file_size(path, sizeEc);
	if (sizeEc || fileBytes > 64u * 1024u * 1024u) {
		error = sizeEc ? "Could not open SVG" : "SVG file exceeds 64 MiB limit";
		return {};
	}
	std::ifstream file(path, std::ios::binary);
	if (!file) {
		error = "Could not open SVG";
		return {};
	}
	std::string contents{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
	std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(contents.data(), "px", 96.f), nsvgDelete);
	if (!image || !image->shapes || !std::isfinite(image->width) || !std::isfinite(image->height)
		|| image->width <= 0.f || image->height <= 0.f) {
		error = "SVG has no supported vector paths";
		return {};
	}
	const float scale = std::min(1.f, dimensionLimit / std::max(image->width, image->height));
	const Size size{std::clamp(static_cast<int>(std::ceil(image->width * scale)), 1, dimensionLimit),
		std::clamp(static_cast<int>(std::ceil(image->height * scale)), 1, dimensionLimit)};
	std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> rasterizer(nsvgCreateRasterizer(), nsvgDeleteRasterizer);
	if (!rasterizer) {
		error = "Could not initialize the SVG rasterizer";
		return {};
	}
	auto pixels = allocate(size, MediaPixels::RGBA8);
	nsvgRasterize(rasterizer.get(), image.get(), 0.f, 0.f, scale, pixels->bytes.data(),
		size.width, size.height, size.width * 4);
	flipRows(*pixels);
	return pixels;
}

#ifdef _WIN32
std::shared_ptr<MediaPixels> loadImage(const std::filesystem::path& path, std::string& error) {
	ComPtr<IWICImagingFactory> factory;
	ComPtr<IWICBitmapDecoder> decoder;
	ComPtr<IWICBitmapFrameDecode> frame;
	ComPtr<IWICFormatConverter> converter;
	if (FAILED(factory.receive(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
			IID_IWICImagingFactory, reinterpret_cast<void**>(factory.out()))))
		|| FAILED(decoder.receive(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
			WICDecodeMetadataCacheOnDemand, decoder.out()))))
		return {};
	if (FAILED(frame.receive(decoder->GetFrame(0, frame.out())))) {
		error = "Could not read the image";
		return {};
	}
	UINT width = 0;
	UINT height = 0;
	if (FAILED(frame->GetSize(&width, &height)) || !validSize(width, height)) {
		error = "Image dimensions must be 1–4096 px";
		return {};
	}
	if (FAILED(converter.receive(factory->CreateFormatConverter(converter.out())))
		|| FAILED(converter->Initialize(frame.get(), GUID_WICPixelFormat64bppRGBA,
			WICBitmapDitherTypeNone, nullptr, 0.f, WICBitmapPaletteTypeCustom))) {
		error = "Could not convert the image to 16-bit RGBA";
		return {};
	}
	auto pixels = allocate({static_cast<int>(width), static_cast<int>(height)}, MediaPixels::RGBA16);
	if (FAILED(converter->CopyPixels(nullptr, width * pixels->bytesPerPixel(), pixels->bytes.size(), pixels->bytes.data()))) {
		error = "Could not decode the image pixels";
		return {};
	}
	flipRows(*pixels);
	return pixels;
}

struct VideoArea {
	Size coded;
	Size visible;
	int left = 0;
	int top = 0;
};

bool readAperture(IMFMediaType* type, const GUID& key, VideoArea& area) {
	MFVideoArea aperture{};
	if (FAILED(type->GetBlob(key, reinterpret_cast<UINT8*>(&aperture), sizeof(aperture), nullptr)))
		return false;
	const int x = aperture.OffsetX.value;
	const int y = aperture.OffsetY.value;
	const int width = aperture.Area.cx;
	const int height = aperture.Area.cy;
	if (x < 0 || y < 0 || width < 1 || height < 1 || width > area.coded.width - x || height > area.coded.height - y)
		return false;
	area.left = x;
	area.top = y;
	area.visible = {width, height};
	return true;
}

void copyVideoRows(MediaPixels& target, const VideoArea& area, const BYTE* top, LONG stride) {
	const int rowBytes = target.size.width * 4;
	for (int y = 0; y < target.size.height; ++y) {
		auto* destination = target.bytes.data() + static_cast<size_t>(target.size.height - 1 - y) * rowBytes;
		std::memcpy(destination, top + static_cast<ptrdiff_t>(area.top + y) * stride + area.left * 4, rowBytes);
		for (int x = 3; x < rowBytes; x += 4)
			destination[x] = 255;
	}
}

bool copyVideoSample(MediaPixels& target, const VideoArea& area, IMFSample* sample, LONG defaultStride) {
	ComPtr<IMFMediaBuffer> buffer;
	if (FAILED(buffer.receive(sample->ConvertToContiguousBuffer(buffer.out()))))
		return false;

	BYTE* data = nullptr;
	LONG stride = 0;
	ComPtr<IMF2DBuffer> surface;
	if (SUCCEEDED(surface.receive(buffer->QueryInterface(IID_IMF2DBuffer, reinterpret_cast<void**>(surface.out()))))
		&& SUCCEEDED(surface->Lock2D(&data, &stride))) {
		const bool valid = std::abs(static_cast<long long>(stride)) >= area.coded.width * 4;
		if (valid)
			copyVideoRows(target, area, data, stride);
		surface->Unlock2D();
		return valid;
	}

	DWORD length = 0;
	if (FAILED(buffer->Lock(&data, nullptr, &length)))
		return false;
	const auto pitch = std::abs(static_cast<long long>(defaultStride));
	const bool valid = pitch >= area.coded.width * 4
		&& pitch * (area.coded.height - 1) + area.coded.width * 4 <= length;
	if (valid) {
		const auto* top = defaultStride < 0 ? data + pitch * (area.coded.height - 1) : data;
		copyVideoRows(target, area, top, defaultStride);
	}
	buffer->Unlock();
	return valid;
}

std::chrono::nanoseconds sampleTime(LONGLONG ticks) {
	constexpr LONGLONG maxTicks = 10'000'000LL * 60 * 60 * 24 * 365;
	return std::chrono::nanoseconds(std::clamp(ticks, -maxTicks, maxTicks) * 100);
}
#else

// Keep stills independent of the optional FFmpeg installation.
std::shared_ptr<MediaPixels> loadImage(const std::filesystem::path& path, std::string& error) {
	int w, h, channels;
	if (!stbi_info(path.c_str(), &w, &h, &channels)) return {};
	if (w <= 0 || h <= 0 || w > dimensionLimit || h > dimensionLimit) {
		error = "Image dimensions must be 1 to 4096 px";
		return {};
	}
	std::unique_ptr<unsigned char, decltype(&stbi_image_free)> data(
		stbi_load(path.c_str(), &w, &h, &channels, 4), stbi_image_free);
	if (!data) return {};
	auto pixels = allocate({w, h}, MediaPixels::RGBA8);
	std::memcpy(pixels->bytes.data(), data.get(), pixels->bytes.size());
	flipRows(*pixels);
	return pixels;
}
#endif

} // namespace

struct MediaDecoder::Implementation {
#ifdef _WIN32
	const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	bool mfStarted = false;
	ComPtr<IMFSourceReader> reader;
#endif
	FfmpegDecoder ffmpeg;
	bool usingFfmpeg = false;
	std::shared_ptr<const MediaPixels> stillImage;
#ifdef _WIN32
	VideoArea videoArea;
	LONG stride = 0;
#endif

	explicit Implementation(std::function<bool()> interrupted, std::shared_ptr<DecoderUpload> upload) : ffmpeg(std::move(interrupted),std::move(upload)) {}

#ifdef _WIN32
	~Implementation() {
		reader.reset();
		if (mfStarted)
			MFShutdown();
		if (SUCCEEDED(com))
			CoUninitialize();
	}

	bool readFormat(std::string& error) {
		ComPtr<IMFMediaType> type;
		UINT32 width = 0;
		UINT32 height = 0;
		if (FAILED(type.receive(reader->GetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, type.out())))
			|| FAILED(MFGetAttributeSize(type.get(), MF_MT_FRAME_SIZE, &width, &height))
			|| !validSize(width, height)) {
			error = "Video dimensions must be 1–4096 px";
			return false;
		}
		const Size coded{static_cast<int>(width), static_cast<int>(height)};
		videoArea = {coded, coded};
		if (!readAperture(type.get(), MF_MT_MINIMUM_DISPLAY_APERTURE, videoArea)
			&& !readAperture(type.get(), MF_MT_GEOMETRIC_APERTURE, videoArea)) {
			ComPtr<IMFMediaType> native;
			UINT32 nativeWidth = 0;
			UINT32 nativeHeight = 0;
			if (SUCCEEDED(native.receive(reader->GetNativeMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0, native.out())))
				&& SUCCEEDED(MFGetAttributeSize(native.get(), MF_MT_FRAME_SIZE, &nativeWidth, &nativeHeight))
				&& nativeWidth && nativeHeight && nativeWidth <= width && nativeHeight <= height)
				videoArea.visible = {static_cast<int>(nativeWidth), static_cast<int>(nativeHeight)};
		}
		UINT32 encodedStride = 0;
		if (SUCCEEDED(type->GetUINT32(MF_MT_DEFAULT_STRIDE, &encodedStride)))
			stride = static_cast<LONG>(encodedStride);
		else if (FAILED(MFGetStrideForBitmapInfoHeader(MFVideoFormat_RGB32.Data1, width, &stride)))
			stride = -static_cast<LONG>(width * 4);
		return true;
	}
#endif
};

MediaDecoder::MediaDecoder(std::function<bool()> interrupted, std::shared_ptr<DecoderUpload> upload)
	: impl(std::make_unique<Implementation>(std::move(interrupted),std::move(upload))) {}
MediaDecoder::~MediaDecoder() = default;

bool MediaDecoder::open(const std::string& path, std::string& error, bool preview, bool native420) {
	ahead.clear();
	cursor = {};
#ifdef _WIN32
	impl->reader.reset();
#endif
	impl->ffmpeg.close();
	impl->usingFfmpeg = false;
	impl->stillImage.reset();
	error.clear();
	const auto filename = std::filesystem::u8path(path);
	std::error_code fileError;
	if (!std::filesystem::is_regular_file(filename, fileError)) {
		error = "Media file is missing or unreadable";
		return false;
	}
	auto extension = filename.extension().u8string();
	for (char& ch : extension) {
		if (ch >= 'A' && ch <= 'Z')
			ch = ch - 'A' + 'a';
	}
	if (extension == ".svg") {
		impl->stillImage = loadSvg(filename, error);
		return !!impl->stillImage;
	}
	if (extension == ".gif" && impl->ffmpeg.available()) {
		impl->usingFfmpeg = impl->ffmpeg.open(filename, error, preview,native420);
		if (impl->usingFfmpeg)
			return true;
		error.clear();
	}
#ifdef _WIN32
	if (SUCCEEDED(impl->com) || impl->com == RPC_E_CHANGED_MODE)
#endif
	{
		impl->stillImage = loadImage(filename, error);
		if (impl->stillImage)
			return true;
		if (!error.empty())
			return false;
	}
	if (impl->ffmpeg.available()) {
		impl->usingFfmpeg = impl->ffmpeg.open(filename, error, preview,native420);
		return impl->usingFfmpeg;
	}
#ifdef _WIN32
	if (FAILED(impl->com) && impl->com != RPC_E_CHANGED_MODE) {
		error = "Windows media decoding could not start";
		return false;
	}
	if (!impl->mfStarted)
		impl->mfStarted = SUCCEEDED(MFStartup(MF_VERSION, MFSTARTUP_LITE));

	ComPtr<IMFAttributes> attrs;
	ComPtr<IMFMediaType> output;
	if (!impl->mfStarted
		|| FAILED(attrs.receive(MFCreateAttributes(attrs.out(), 1)))
		|| FAILED(attrs->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE))
		|| FAILED(impl->reader.receive(MFCreateSourceReaderFromURL(filename.c_str(), attrs.get(), impl->reader.out())))
		|| FAILED(impl->reader->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE))
		|| FAILED(impl->reader->SetStreamSelection(MF_SOURCE_READER_FIRST_VIDEO_STREAM, TRUE))
		|| FAILED(output.receive(MFCreateMediaType(output.out())))
		|| FAILED(output->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video))
		|| FAILED(output->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32))
		|| FAILED(impl->reader->SetCurrentMediaType(MF_SOURCE_READER_FIRST_VIDEO_STREAM, nullptr, output.get()))) {
		error = "Could not open media with a Windows codec";
		impl->reader.reset();
		return false;
	}
	return impl->readFormat(error);
#else
	error = "Install ffmpeg and ffprobe to open this media";
	return false;
#endif
}

std::unique_ptr<MediaDecoder> MediaDecoder::duplicate() const {
	if(!impl->usingFfmpeg)return {};
	auto copy=std::make_unique<MediaDecoder>();
	copy->impl->ffmpeg.copySource(impl->ffmpeg);
	copy->impl->usingFfmpeg=true;
	return copy;
}

void MediaDecoder::adopt(MediaDecoder& prepared) {
	ahead.swap(prepared.ahead);
	impl.swap(prepared.impl);
	impl->ffmpeg.activate();
	std::swap(cursor,prepared.cursor);
}

bool MediaDecoder::usesFfmpeg() const { return impl->usingFfmpeg; }
#ifdef _WIN32
bool MediaDecoder::isVideo() const { return impl->usingFfmpeg || !!impl->reader; }
#else
bool MediaDecoder::isVideo() const { return impl->usingFfmpeg; }
#endif
std::shared_ptr<const MediaPixels> MediaDecoder::still() const { return impl->stillImage; }

void MediaDecoder::bufferAhead(size_t bytes){
	// Reserve a few more pictures for a late clock tick. The saved frame
	// addresses still describe the origin and index of the actual pipe.
	std::deque<ClipFrame> buffered;
	std::string error;
	while(bytes && buffered.size()<4){
		auto frame=next(error);
		if(!frame.pixels)break;
		bytes-=std::min(bytes,frame.pixels->byteCount());
		buffered.push_back(std::move(frame));
	}
	ahead.swap(buffered);
}

ClipFrame MediaDecoder::next(std::string& error) {
	if(!ahead.empty()){
		error.clear();
		auto frame=std::move(ahead.front());
		ahead.pop_front();
		return frame;
	}
	auto result = decode(error);
	result.address = cursor;
	if (result.pixels)
		++cursor.index;
	return result;
}

ClipFrame MediaDecoder::decode(std::string& error) {
	if (impl->usingFfmpeg)
		return impl->ffmpeg.next(error);
	error.clear();
#ifdef _WIN32
	for (;;) {
		DWORD flags = 0;
		LONGLONG timestamp = 0;
		ComPtr<IMFSample> sample;
		if (FAILED(sample.receive(impl->reader->ReadSample(MF_SOURCE_READER_FIRST_VIDEO_STREAM, 0,
			nullptr, &flags, &timestamp, sample.out()))) || (flags & MF_SOURCE_READERF_ERROR)) {
			error = "Could not decode the next video frame";
			return {};
		}
		if ((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !impl->readFormat(error))
			return {};
		if (!sample) {
			if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
				return {};
			continue;
		}
		auto pixels = allocate(impl->videoArea.visible, MediaPixels::BGRA8);
		pixels->sourceBits = 8;
		if (!copyVideoSample(*pixels, impl->videoArea, sample.get(), impl->stride)) {
			error = "Could not read the decoded video pixels";
			return {};
		}
		LONGLONG duration = 0;
		sample->GetSampleDuration(&duration);
		return {std::move(pixels), sampleTime(timestamp), sampleTime(duration)};
	}
#else
	return {};
#endif
}

std::chrono::nanoseconds MediaDecoder::duration() const {
	if (impl->usingFfmpeg)
		return impl->ffmpeg.duration();
#ifdef _WIN32
	PROPVARIANT value{};
	if (!impl->reader || FAILED(impl->reader->GetPresentationAttribute(MF_SOURCE_READER_MEDIASOURCE, MF_PD_DURATION, &value)))
		return {};
	const auto duration = value.vt == VT_UI8 ? sampleTime(static_cast<LONGLONG>(value.uhVal.QuadPart))
		: (value.vt == VT_I8 ? sampleTime(value.hVal.QuadPart) : std::chrono::nanoseconds{});
	PropVariantClear(&value);
	return std::max(std::chrono::nanoseconds{}, duration);
#else
	return {};
#endif
}

bool MediaDecoder::seek(std::chrono::nanoseconds time, std::string& error) {
	ahead.clear();
	cursor = {uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(time).count()), 0};
	if (impl->usingFfmpeg)
		return impl->ffmpeg.seek(time, error);
	error.clear();
#ifdef _WIN32
	PROPVARIANT position{};
	position.vt = VT_I8;
	position.hVal.QuadPart = time.count() / 100;
	if (SUCCEEDED(impl->reader->SetCurrentPosition(GUID_NULL, position)))
		return true;
#endif
	error = "Could not seek in the clip";
	return false;
}

bool MediaDecoder::rewind(std::string& error) { return seek({}, error); }

} // namespace video
