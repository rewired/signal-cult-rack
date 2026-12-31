"""Fit a Koren-form transfer to JJ ECC83S ratings and 250 V load examples."""
import numpy as np
from scipy.optimize import least_squares


def law(x, p, g):
    mu, k, ex, kv, kg, contact, knee = x
    return 2e3 * (p/k * np.logaddexp(0, k*(1/mu + (g+contact)/np.sqrt(kv+p*p))))**ex / kg * p/(p+knee)


seed = np.array([100, 600, 1.4, 300, 1060, 0, 0])
# JJ ECC83S p. 2, plate 25..300 V in 25 V steps, 0 to -4 V in -0.5 V steps.
# Omitted columns are past the end of each trace. Hold out 75, 150, 225, 300 V.
rows = [
    [0.65, 1.144, 1.626, 2.129, 2.63, 3.168, 3.787, 4.44, 4.977],
    [0.195, 0.446, 0.797, 1.21, 1.676, 2.196, 2.732, 3.289, 3.878, 4.489],
    [0.012, 0.105, 0.24, 0.453, 0.793, 1.206, 1.69, 2.21, 2.745, 3.302, 3.874],
    [0, 0, 0.02, 0.108, 0.277, 0.504, 0.826, 1.202, 1.632, 2.133, 2.686],
    [0, 0, 0, 0, 0.053, 0.143, 0.286, 0.501, 0.823, 1.199, 1.648, 2.143],
    [0, 0, 0, 0, 0, 0, 0.036, 0.125, 0.291, 0.499, 0.777, 1.118],
    [0, 0, 0, 0, 0, 0, 0, 0, 0.07, 0.176, 0.362, 0.595],
    [0, 0, 0, 0, 0, 0, 0, 0, 0, 0.016, 0.096, 0.198],
    [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0.018],
]
points = [(25*j, -.5*k, i) for k, row in enumerate(rows)
          for j, i in enumerate(row, 1) if j % 3 and i > 0]


def cost(x):
    gm = (law(x, 250, -1.999) - law(x, 250, -2.001))*500
    gp = (law(x, 250.1, -2) - law(x, 249.9, -2))*5000
    return ([(law(x, 250, -2)-1.2)/.015] + [(law(x, p, g)-i)/(.04+.035*i) for p, g, i in points] +
            [(gm-1.6)/.04, (gp-16)/.4] + list((x-seed)/[10, 150, .25, 500, 350, .4, 20]))


x = least_squares(cost, seed, bounds=([70, 200, 1.05, 1, 400, -.7, 0], [130, 1500, 2, 4000, 3500, .7, 100])).x
print(x)
for train in [True, False]:
    err = [law(x, j*25, -.5*k)-i for k, row in enumerate(rows)
           for j, i in enumerate(row, 1) if bool(j % 3) == train and i > 0]
    print(train, len(err), np.mean(np.square(err))**.5, max(abs(np.array(err))))
print(law(x, 250, -2), cost(x)[-7:-5])
