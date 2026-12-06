#include "encoder.hpp"

#include <stdexcept>
#include <string>

namespace opencctv {
namespace {

std::string size_text(int width, int height) {
  return std::to_string(width) + "x" + std::to_string(height);
}

// Throws std::runtime_error with FFmpeg's text if code is an error.
void check_ffmpeg(int code, const std::string& action) {
  if (code < 0) throw std::runtime_error(action + ": " + libav::error_text(code));
}

}  // namespace

Encoder::Encoder(int width, int height) {
  if (width <= 0 || height <= 0 || width % 2 != 0 || height % 2 != 0) {
    throw std::invalid_argument("video frames need a positive, even width and height, not " +
                                size_text(width, height));
  }
  libav::quiet_ffmpeg_logs();

  const AVCodec* codec = avcodec_find_encoder_by_name("libx264");
  if (codec == nullptr) throw std::runtime_error("this FFmpeg was built without libx264");

  context_.reset(avcodec_alloc_context3(codec));
  if (!context_) throw std::bad_alloc();
  context_->width = width;
  context_->height = height;
  context_->pix_fmt = AV_PIX_FMT_YUV420P;
  context_->time_base = {1, 1'000'000};  // timestamps are in microseconds
  context_->framerate = {25, 1};         // a hint for rate control and the H.264 level; frames are
                                         // still timed by their timestamps
  context_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;

  AVDictionary* options = nullptr;
  av_dict_set(&options, "preset", "veryfast", 0);  // cheap enough to run many streams per host
  av_dict_set(&options, "tune", "zerolatency", 0);
  av_dict_set(&options, "profile", "baseline", 0);  // x264's baseline is constrained baseline
  // SPS/PPS on every keyframe, and keyframes only when encode() asks: no extra ones at scene
  // cuts, which flat synthetic video triggers all the time.
  av_dict_set(&options, "x264-params", "repeat-headers=1:scenecut=0", 0);
  int opened = avcodec_open2(context_.get(), codec, &options);
  av_dict_free(&options);
  check_ffmpeg(opened, "can't open the H.264 encoder");

  converter_.reset(sws_getContext(width, height, AV_PIX_FMT_BGR24, width, height,
                                  AV_PIX_FMT_YUV420P, SWS_BILINEAR, nullptr, nullptr, nullptr));
  picture_.reset(av_frame_alloc());
  if (!converter_ || !picture_) throw std::bad_alloc();
  picture_->format = AV_PIX_FMT_YUV420P;
  picture_->width = width;
  picture_->height = height;
  check_ffmpeg(av_frame_get_buffer(picture_.get(), 0), "can't allocate a video frame");
}

void Encoder::check(const Frame& frame) const {
  if (frame.width != context_->width || frame.height != context_->height) {
    throw std::invalid_argument(
        "frame size changed from " + size_text(context_->width, context_->height) + " to " +
        size_text(frame.width, frame.height) + "; a stream keeps the size of its first frame");
  }
  if (frame.stride < frame.width * 3) {
    throw std::invalid_argument("frame stride " + std::to_string(frame.stride) +
                                " is less than width * 3");
  }
  auto needed = static_cast<std::size_t>(frame.stride) * (frame.height - 1) + frame.width * 3;
  if (frame.data.size() < needed) {
    throw std::invalid_argument("frame data holds " + std::to_string(frame.data.size()) +
                                " bytes; its size and stride need " + std::to_string(needed));
  }
}

std::vector<libav::PacketPtr> Encoder::encode(const Frame& frame, std::int64_t time_us) {
  check(frame);
  check_ffmpeg(av_frame_make_writable(picture_.get()), "can't write to a video frame");
  const std::uint8_t* rows[] = {frame.data.data()};
  const int strides[] = {frame.stride};
  sws_scale(converter_.get(), rows, strides, 0, frame.height, picture_->data, picture_->linesize);

  picture_->pts = time_us;
  bool keyframe = keyframe_requested_ || time_us - last_keyframe_us_ >= kKeyframeIntervalUs;
  picture_->pict_type = keyframe ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
  if (keyframe) {
    keyframe_requested_ = false;
    last_keyframe_us_ = time_us;
  }
  check_ffmpeg(avcodec_send_frame(context_.get(), picture_.get()), "can't encode a frame");

  std::vector<libav::PacketPtr> packets;
  while (true) {
    libav::PacketPtr packet(av_packet_alloc());
    if (!packet) throw std::bad_alloc();
    int received = avcodec_receive_packet(context_.get(), packet.get());
    if (received == AVERROR(EAGAIN)) break;
    check_ffmpeg(received, "can't encode a frame");
    packets.push_back(std::move(packet));
  }
  return packets;
}

}  // namespace opencctv
