"""よく使う区間の並び。measure.py signal --preset <名前> で使う。プラグイン固有の並びは、これを呼んでから区間を足してもよい"""

SETTLE = 10.0  # バースト・hold の前に置く無音 (秒)。前の区間の圧縮から戻りきってから測る


def dynamics(b):
    """コンプ・リミッターなど、レベルでゲインが変わるプラグイン向け (約 3 分 20 秒)"""
    b.steps("level_steps_1k", freq=1000, levels=range(-40, 1, 2), step_sec=1.5)
    b.silence(SETTLE)
    b.bursts("bursts_1k", freq=1000, base_dbfs=-30, burst_dbfs=-6, durations=(0.05, 0.2, 1.0, 4.0), lead_sec=2.0, tail_sec=8.0)
    b.silence(SETTLE)
    b.bursts("long_hold_1k", freq=1000, base_dbfs=-30, burst_dbfs=-12, durations=(20.0,), lead_sec=2.0, tail_sec=15.0,
             purpose="-12 dBFS を 20 秒続けてから -30 dBFS に落とす。長く圧縮した後のリリース (数秒かかる戻り) を測る")
    tonal(b)


def tonal(b):
    """EQ・サチュレーターなど、レベルで振る舞いが変わりにくいプラグイン向け (約 1 分 10 秒)。倍音・周波数特性・素材"""
    b.tones("tones", freqs=(50, 100, 200, 1000, 5000, 10000), levels=(-18, -6))
    b.noise("pink_noise", dbfs_rms=-18, seconds=10.0)
    b.music("drums", source="drums", align=True)
    b.music("bass", source="bass")


PRESETS = {"dynamics": dynamics, "tonal": tonal}
