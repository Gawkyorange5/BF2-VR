#pragma once
namespace CleanVR { namespace ShellWind {
// Short, finite PCM buffers expire even if rendering stops unexpectedly.
void Update(float intensity);
void Stop();
}}
