% doppler_spread.m
% David Rowe Jan 2016
%
% Returns gaussian filtered doppler spreading function samples for HF channel
% modelling.  Used PathSim technical guide as a reference - thanks Moe!
%
% Prior to Dec 2026 the filter was designed with the Gaussian power spectrum as
% its amplitude response, so the realised spread was 1/sqrt(2) of
% dopplerSpreadHz (codec2 Issue #76). The callers in this repo now pass the
% spread their channels have historically used, e.g. MPP 1/sqrt(2) = 0.71 Hz.

function [spread_FsHz states] = doppler_spread(dopplerSpreadHz, FsHz, Nsam)

  % start with low Fs so we can work with a reasonable filter length

  sigma = dopplerSpreadHz/2;
  lowFs = ceil(10*dopplerSpreadHz);
  Ntaps = 100;
  Nsam_low = ceil(Nsam*lowFs/FsHz + Ntaps); % fill filter memory
  
  % Gaussian Doppler power spectrum, with a 2*sigma width of dopplerSpreadHz
  % (ITU-R F.1487). The filter amplitude response is the square root of the
  % power spectrum, as the PSD of filtered noise is |H(f)|^2.

  x = 0:lowFs/100:lowFs/2;
  y = (1/(sigma*sqrt(2*pi)))*exp(-(x.^2)/(2*sigma*sigma));
  b = fir2(Ntaps-1, x/(lowFs/2), sqrt(y));
  
  % generate the spreading samples

  spread_lowFs = filter(b,1,randn(1,Nsam_low) + j*randn(1,Nsam_low));

  % resample to FsHz, scaling for desired spreadFreqHz

  spread_FsHz = resample(spread_lowFs(Ntaps+1:Nsam_low), FsHz, lowFs);
  assert(length(spread_FsHz) >= Nsam);
  
  % return some states for optional unit testing
  states.x = x;
  states.y = y;
  states.b = b;

endfunction


