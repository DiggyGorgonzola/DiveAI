import numpy as np
import pandas as pd
import matplotlib.pyplot as plt
import matplotlib.colors as colors
import matplotlib.axes as axes
import matplotlib.patheffects as pe
import math
from scipy.optimize import curve_fit
import sys
import random
names = []
for i in range(len(sys.argv)-1):
    names.append(colors.hsv_to_rgb((i/(len(sys.argv)-1), 1, 1)))
fig = plt.figure(figsize=(10, 6))
lower_boundaries = []
frequencies = []
cumulative_frequency = []
maxlen = 0
llb = 0
for i in range(len(sys.argv)-1):
    argument = sys.argv[i+1]
    lower_boundaries.append([])
    frequencies.append([])
    cumulative_frequency.append([])
    with open(argument,"r") as file:
        lines = file.readlines()
        for _ in lines:
            b,c = _.split(",")
            lower_boundaries[-1].append(int(b))
            frequencies[-1].append(int(c))
    file.close()
    cumulative_frequency[-1] = np.cumsum(frequencies[-1][::-1])[::-1]
    cumulative_frequency[-1] = [(100*k/cumulative_frequency[-1][0]) for k in cumulative_frequency[-1]]
    if len(cumulative_frequency[-1]) > maxlen: maxlen = len(cumulative_frequency[-1])
    if lower_boundaries[-1][-1] > llb: llb = lower_boundaries[i][-1]
for i in range(len(lower_boundaries)):
    aa=len(lower_boundaries[i])
    bb=len(cumulative_frequency[i])
    x = np.array(lower_boundaries[i][int(.2*aa):int(.8*aa)], dtype=float)
    y = np.array(cumulative_frequency[i][int(.2*bb):int(.8*bb)], dtype=float)
    # Remove invalid values
    valid = (x > 0) & (y > 0)

    log_x = np.log(x[valid])
    log_y = np.log(y[valid])
    # Linear regression
    slope, intercept = np.polyfit(log_x, log_y, 1)

    x_fit = np.linspace(min(x[valid]), max(x[valid]), 500)

    y_fit = np.exp(intercept) * x_fit**slope



    g = names[i]
    plt.plot(
        lower_boundaries[i],
        cumulative_frequency[i],
        color=g,
        linewidth=2,
        label=sys.argv[i+1],
        path_effects=[
            pe.Stroke(linewidth=5,foreground="black"),
            pe.Normal(),
        ]
    )
    plt.plot(
        x_fit, 
        y_fit, 
        color=g, 
        linewidth=2,
        label=f"Pareto fit ({sys.argv[i+1]}: {slope:.2f})",
        path_effects=[
            pe.Stroke(linewidth=5,foreground="red"),
            pe.Normal(),
        ]
    )
# Logarithmic Y-axis X-axis
plt.xscale('log')
plt.yscale('log')
plt.ylim(100/maxlen,100)
plt.xlim(0,llb+1000)

plt.xlabel('score')
plt.ylabel("% of games")

plt.grid(True, which='both', linestyle='--', alpha=0.5)

plt.tight_layout()

plt.savefig(
    'graph.png',
    dpi=300
)
print(f"Fitted alpha: {slope:.2f}\nintercept: {intercept:2f}")
plt.legend()
plt.show()
