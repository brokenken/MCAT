package org.mcat.vpn;

import android.app.PendingIntent;
import android.content.Intent;
import android.graphics.drawable.Icon;
import android.widget.Toast;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

public final class McatTileService extends TileService {
    private final Handler main = new Handler(Looper.getMainLooper());
    private final Runnable poll = new Runnable() {
        @Override public void run() { update(); main.postDelayed(this, 1000); }
    };
    @Override public void onStartListening() {
        super.onStartListening(); main.removeCallbacks(poll); poll.run();
    }
    @Override public void onStopListening() { main.removeCallbacks(poll); super.onStopListening(); }
    @Override public void onDestroy() { main.removeCallbacks(poll); super.onDestroy(); }
    private void update() {
        Tile tile = getQsTile();
        if (tile == null) return;
        String state = McatVpnService.state;
        boolean running = "running".equals(state), starting = "starting".equals(state) || "reconnecting".equals(state);
        tile.setState(running || starting ? Tile.STATE_ACTIVE : "stopping".equals(state) ? Tile.STATE_UNAVAILABLE : Tile.STATE_INACTIVE);
        tile.setLabel("MCAT VPN");
        tile.setIcon(Icon.createWithResource(this, R.drawable.ic_mcat_mono));
        if (Build.VERSION.SDK_INT >= 29) tile.setSubtitle(running ? "VPN запущен" : starting ? "Подключение…" : state.startsWith("error:") ? "Ошибка запуска" : "Отключено");
        tile.updateTile();
    }
    @Override public void onClick() {
        super.onClick();
        if (isLocked()) { unlockAndRun(this::toggle); } else toggle();
    }
    private void toggle() {
        String state = McatVpnService.state;
        if ("stopping".equals(state)) return;
        if ("running".equals(state) || "starting".equals(state) || "reconnecting".equals(state)) {
            McatActivity.requestStop();
            return;
        }
        McatActivity.TileStart result = McatActivity.startFromTile(this);
        update();
        if (result == McatActivity.TileStart.STARTED || result == McatActivity.TileStart.BUSY) return;
        if (result == McatActivity.TileStart.ERROR) {
            Toast.makeText(this, "Не удалось запустить VPN из шторки", Toast.LENGTH_SHORT).show();
            return;
        }
        // Open the UI only for first setup or renewed Android VPN consent.
        // No VLESS link or token is placed in an exported Activity Intent.
        if (result == McatActivity.TileStart.NEED_PERMISSION) McatActivity.requestTileStart();
        Intent open = new Intent(this, McatActivity.class)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_SINGLE_TOP);
        if (Build.VERSION.SDK_INT >= 34) {
            PendingIntent pending = PendingIntent.getActivity(this, 4300, open,
                PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT);
            startActivityAndCollapse(pending);
        } else startActivityAndCollapse(open);
    }
}
