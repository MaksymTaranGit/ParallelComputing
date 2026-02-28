import matplotlib.pyplot as plt

threads = [4, 8, 16, 32, 64, 128, 256]

data_sets = {
    "N = 100,000": {
        "mutex": [1.484, 1.6163, 2.1865, 3.1505, 4.954, 10.0841, 16.2273],
        "atomic": [0.4345, 0.663, 1.1727, 2.2245, 4.5683, 8.0239, 14.62]
    },
    "N = 1,000,000": {
        "mutex": [11.0591, 16.7669, 21.4828, 21.5367, 22.5551, 18.3873, 17.472],
        "atomic": [2.1997, 2.3078, 3.0792, 3.176, 4.1267, 6.8569, 14.0009]
    },
    "N = 100,000,000": {
        "mutex": [674.655, 1622.82, 2445.55, 2104.67, 1769.37, 2076.16, 2106.94],
        "atomic": [216.223, 176.961, 936.972, 418.943, 930.405, 438.624, 433.286]
    },
    "N = 1,000,000,000": {
        "mutex": [7081.47, 14399.9, 31747.7, 18831.5, 17945.1, 17795.1, 18164.2],
        "atomic": [1957.16, 9251.66, 9448.04, 9382.28, 9375.8, 9405.88, 9454.07]
    },
    "N = 2,000,000,000": {
        "mutex": [14009.7, 32899.9, 63650.4, 44370.6, 41667.1, 35806.1, 44025.1],
        "atomic": [3733.72, 3439.33, 19059.0, 8645.59, 8863.42, 18963.4, 8837.66]
    }
}


def plot_results(data_dict, thread_list):
    for n_label, results in data_dict.items():
        plt.figure(figsize=(10, 6))

        plt.plot(thread_list, results["mutex"],
                 marker='o', linestyle='-', linewidth=2, label='Mutex (Blocking)', color='red')

        plt.plot(thread_list, results["atomic"],
                 marker='s', linestyle='--', linewidth=2, label='Atomic (Non-blocking/CAS)', color='blue')

        plt.title(f'Порівняння швидкодії: Mutex vs Atomic ({n_label})', fontsize=14)
        plt.xlabel('Кількість потоків', fontsize=12)
        plt.ylabel('Час виконання (мс)', fontsize=12)
        plt.xscale('log', base=2)
        plt.xticks(thread_list, labels=thread_list)
        plt.grid(True, which="both", ls="-", alpha=0.5)
        plt.legend()

        plt.show()


if __name__ == "__main__":
    plot_results(data_sets, threads)