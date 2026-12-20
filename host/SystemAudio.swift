// ScreenCaptureKit sends 48 kHz float stereo to the host over stdout.
// Only audio is registered. No microphone or screen frames are requested.
import Foundation
import AVFoundation
import ScreenCaptureKit

@available(macOS 13, *)
final class Capture: NSObject, SCStreamOutput, SCStreamDelegate {
    func stream(_ stream: SCStream, didStopWithError error: Error) {
        fputs("System audio stopped: \(error)\n", stderr)
        exit(1)
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sample: CMSampleBuffer,
                of type: SCStreamOutputType) {
        guard type == .audio, sample.isValid, sample.numSamples > 0,
              let description = sample.formatDescription,
              let asbd = CMAudioFormatDescriptionGetStreamBasicDescription(description),
              let format = AVAudioFormat(streamDescription: asbd),
              format.commonFormat == .pcmFormatFloat32,
              format.sampleRate == 48000, format.channelCount == 2,
              let buffer = AVAudioPCMBuffer(pcmFormat: format,
                                            frameCapacity: AVAudioFrameCount(sample.numSamples))
        else { return }
        buffer.frameLength = buffer.frameCapacity
        guard CMSampleBufferCopyPCMDataIntoAudioBufferList(sample, at: 0,
                  frameCount: Int32(sample.numSamples), into: buffer.mutableAudioBufferList) == noErr,
              let planes = buffer.floatChannelData else { return }
        var data = [Float](repeating: 0, count: 2 * sample.numSamples)
        for i in 0..<sample.numSamples {
            data[2*i] = planes[0][i * buffer.stride]
            data[2*i+1] = planes[1][i * buffer.stride]
        }
        data.withUnsafeBytes { FileHandle.standardOutput.write(Data($0)) }
    }

    func run() async throws {
        let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: true)
        guard let display = content.displays.first else { throw CocoaError(.fileReadUnknown) }
        let filter = SCContentFilter(display: display, excludingWindows: [])
        let config = SCStreamConfiguration()
        config.capturesAudio = true
        config.sampleRate = 48000
        config.channelCount = 2
        config.width = 8
        config.height = 8
        config.minimumFrameInterval = CMTime(value: 1, timescale: 1)
        let stream = SCStream(filter: filter, configuration: config, delegate: self)
        try stream.addStreamOutput(self, type: .audio, sampleHandlerQueue: DispatchQueue(label: "audio"))
        try await stream.startCapture()
        defer { withExtendedLifetime(stream) {} }
        let parent = getppid()
        while parent != 1 && getppid() == parent {
            try await Task.sleep(nanoseconds: 1_000_000_000)
        }
    }
}

@main
struct SystemAudio {
    static func main() async throws {
        guard #available(macOS 13, *) else { exit(1) }
        try await Capture().run()
    }
}
