% doppler_spread_test.m
%
% Regression test for doppler_spread(): measures the realised 2-sigma Doppler
% spread of the fading samples from their autocorrelation, and checks it
% matches the requested spread. For a Gaussian Doppler power spectrum with
% standard deviation s, the autocorrelation is R(tau) = exp(-2*pi^2*s^2*tau^2).
%
% usage (from codec2/octave): octave-cli -qf --eval "doppler_spread_test"

function doppler_spread_test()
  pkg load signal
  randn('seed',1);
  Fs = 8000; Nsecs = 600; tol = 0.1; pass = 1;
  for d = [1.0 2.0]
    s = doppler_spread(d, Fs, Fs*Nsecs);
    s = s(1:Fs*Nsecs);
    est = [];
    for lag_s = [0.05 0.1 0.15 0.2]/d
      k = round(lag_s*Fs);
      R = abs(sum(conj(s(1:end-k)).*s(1+k:end))/sum(abs(s).^2));
      est(end+1) = sqrt(-log(R)/(2*pi^2*(k/Fs)^2));
    end
    measured = 2*mean(est);
    ok = abs(measured - d)/d < tol;
    printf("requested: %3.1f Hz measured: %5.3f Hz %s\n", d, measured, ifelse(ok, "OK", "FAIL"));
    pass = pass && ok;
  end
  if pass, printf("PASS\n"); else printf("FAIL\n"); end
endfunction

function r = ifelse(c, a, b)
  if c, r = a; else r = b; end
endfunction
