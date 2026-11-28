/*
 * media.js —— 哪些文件名算"能播的歌曲"
 *
 * `drive.list` 的条目里，文件带上 `song` 就等于告诉主程序"这是一首歌"：界面按歌曲行画、
 * 勾上能加进歌单、点一下就去解析并播放。所以**只有播放器真能打开的（音频 / 视频）才给 `song`**；
 * lrc、txt、jpg、nfo 这些当普通文件行显示（没有加歌按钮，整目录加歌也不会收进去）。
 *
 * 后缀表与主程序的扫描规则同一套：`lib/share/manager/FileFinder.dart` 的 `defAudioFileEXT` /
 * `defVideoFileEXT`（主程序扫描本地目录、判断能不能播用的就是它们）。主程序加了新后缀时要跟着改
 * 这里；也可以运行期问一次主程序当前的表（能力 `musicxx.media.kernel`，返回里的
 * `kernel.audioExtensions` / `videoExtensions`）。
 */

var FtpMedia = globalThis.FtpMedia || (globalThis.FtpMedia = {});

(function (ns) {
  "use strict";

  /// 音频后缀（小写、不带点）
  var AUDIO_EXT = {
    aac: 1, adt: 1, adts: 1, alac: 1, amr: 1, ape: 1, ac3: 1, ac4: 1,
    aif: 1, aiff: 1, aifc: 1, au: 1, caf: 1, dts: 1, dtshd: 1, dtsma: 1,
    dsf: 1, dff: 1, diff: 1, dss: 1, fla: 1, flac: 1, flic: 1, mpc: 1,
    mlp: 1, mp1: 1, mp2: 1, mp3: 1, m4a: 1, m4b: 1, m4p: 1, m4r: 1,
    mka: 1, oma: 1, ogg: 1, oga: 1, opus: 1, ra: 1, rmi: 1, thd: 1,
    tta: 1, tak: 1, voc: 1, wv: 1, wav: 1, wma: 1, wm: 1
  };

  /// 视频后缀（小写、不带点）：视频也是歌曲（主程序支持音视频），别把它们当普通文件
  var VIDEO_EXT = {
    "3gp": 1, "3g2": 1, "3gp2": 1, "3gpp": 1, "4xm": 1, avc: 1, avi: 1, av1: 1,
    asf: 1, avs: 1, cavs: 1, cine: 1, derf: 1, drc: 1, flv: 1, flm: 1,
    ffv1: 1, h261: 1, h263: 1, h264: 1, h26l: 1, "264": 1, hevc: 1, "265": 1,
    h265: 1, iamf: 1, m4s: 1, mp4: 1, mxf: 1, mcc: 1, mkv: 1, mov: 1,
    m4v: 1, mp4v: 1, mlv: 1, m2v: 1, mpg: 1, mpeg: 1, m1v: 1, mpa: 1,
    mpe: 1, mtv: 1, m2ts: 1, mts: 1, m2t: 1, ogv: 1, rm: 1, rmvb: 1,
    ram: 1, rgb: 1, qsv: 1, swf: 1, ts: 1, vob: 1, yuv: 1, webm: 1, wmv: 1
  };

  /// 取后缀：小写、不带点；没有后缀（或最后一段是空的）给空串
  ns.extOf = function (name) {
    var text = String(name === undefined || name === null ? "" : name);
    var at = text.lastIndexOf(".");
    if (at < 0 || at === text.length - 1) {
      return "";
    }
    return text.substring(at + 1).toLowerCase();
  };

  /// 音视频文件吗
  ///
  /// 目录列表里用它决定一个文件要不要写成"歌曲"：不是音视频的文件只给普通文件行。
  ns.isMediaName = function (name) {
    var ext = ns.extOf(name);
    return AUDIO_EXT[ext] === 1 || VIDEO_EXT[ext] === 1;
  };

  /// 歌名：音视频文件名去掉后缀（不是音视频就给原名）
  ///
  /// 给 `data.song` 当歌名用：带后缀的歌进了歌单到处都显示成 `c.ogg`。
  /// 目录列表的**条目标题**不受影响（那里就是文件名，可以带后缀）。
  ns.songNameOf = function (name) {
    var text = String(name === undefined || name === null ? "" : name);
    var ext = ns.extOf(text);
    if (!ns.isMediaName(text)) {
      return text;
    }
    return text.substring(0, text.length - ext.length - 1);
  };

})(FtpMedia);
