# Older WSPR and WorldView installations

For a first installation, use the [SystemRescue instructions](../README.md#install-with-systemrescue). These commands are for maintaining older installations with access to the running K4 Linux shell.

Save settings and stop calibration, transmission and monitoring. Leave the radio in receive. Extract the inner `K4-WSPR-Install.zip` on your computer to obtain the `K4-WSPR` folder containing `install.py`, `manifest.json` and `payload/`. Keep the entire folder together.

## Update from the K4 shell

Use this procedure for v0.1.x or v0.2.0, the move from two Fn buttons to one, or an installation without **Upgrade from USB**. These older versions can have a different set of installed files.

1. Transfer the extracted **new** package to the K4. Also copy the `manifest.json` from the **currently installed** package to a separate location on the K4.
2. In the new `K4-WSPR` folder, run the following as root. Replace the example paths with the old manifest and a new backup directory. The installer checks the installed files against the old manifest, then creates the backup directory itself.

   ```sh
   python3 install.py upgrade \
     --previous /path/to/previous/manifest.json \
     --backup /path/to/new-backup
   ```

3. Restart the K4 normally and verify both apps open from **Fn**. Save the backup and previous package on your computer.

## Remove an older version

**If Setup has no Uninstall button**, transfer the extracted package matching the installed version to the K4. From its `K4-WSPR` folder, run `python3 install.py remove` as root, then restart the K4 normally. Settings, logins, calibration, reports and history remain on the radio.
