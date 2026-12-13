// SPDX-License-Identifier: GPL-2.0+
/*
 * Special Initializers for certain USB Mass Storage devices
 *
 * Current development and maintenance by:
 *   (c) 1999, 2000 Matthew Dharm (mdharm-usb@one-eyed-alien.net)
 *
 * This driver is based on the 'USB Mass Storage Class' document. This
 * describes in detail the protocol used to communicate with such
 * devices.  Clearly, the designers had SCSI and ATAPI commands in
 * mind when they created this document.  The commands are all very
 * similar to commands in the SCSI-II and ATAPI specifications.
 *
 * It is important to note that in a number of cases this class
 * exhibits class-specific exemptions from the USB specification.
 * Notably the usage of NAK, STALL and ACK differs from the norm, in
 * that they are used to communicate wait, failed and OK on commands.
 *
 * Also, for certain devices, the interrupt endpoint is used to convey
 * status of a command.
 */

#include <linux/errno.h>
#include <linux/slab.h>

#include "usb.h"
#include "initializers.h"
#include "debug.h"
#include "transport.h"

/*
 * This places the Shuttle/SCM USB<->SCSI bridge devices in multi-target
 * mode
 */
int usb_stor_euscsi_init(struct us_data *us)
{
	int result;

	usb_stor_dbg(us, "Attempting to init eUSCSI bridge...\n");
	result = usb_stor_control_msg(us, us->send_ctrl_pipe,
			0x0C, USB_RECIP_INTERFACE | USB_TYPE_VENDOR,
			0x01, 0x0, NULL, 0x0, 5 * HZ);
	usb_stor_dbg(us, "-- result is %d\n", result);

	return 0;
}

/*
 * This function is required to activate all four slots on the UCR-61S2B
 * flash reader
 */
int usb_stor_ucr61s2b_init(struct us_data *us)
{
	struct bulk_cb_wrap *bcb = (struct bulk_cb_wrap*) us->iobuf;
	struct bulk_cs_wrap *bcs = (struct bulk_cs_wrap*) us->iobuf;
	int res;
	unsigned int partial;
	static char init_string[] = "\xec\x0a\x06\x00$PCCHIPS";

	usb_stor_dbg(us, "Sending UCR-61S2B initialization packet...\n");

	bcb->Signature = cpu_to_le32(US_BULK_CB_SIGN);
	bcb->Tag = 0;
	bcb->DataTransferLength = cpu_to_le32(0);
	bcb->Flags = bcb->Lun = 0;
	bcb->Length = sizeof(init_string) - 1;
	memset(bcb->CDB, 0, sizeof(bcb->CDB));
	memcpy(bcb->CDB, init_string, sizeof(init_string) - 1);

	res = usb_stor_bulk_transfer_buf(us, us->send_bulk_pipe, bcb,
			US_BULK_CB_WRAP_LEN, &partial);
	if (res)
		return -EIO;

	usb_stor_dbg(us, "Getting status packet...\n");
	res = usb_stor_bulk_transfer_buf(us, us->recv_bulk_pipe, bcs,
			US_BULK_CS_WRAP_LEN, &partial);
	if (res)
		return -EIO;

	return 0;
}

/* This places the HUAWEI E220 devices in multi-port mode */
int usb_stor_huawei_e220_init(struct us_data *us)
{
	int result;

	result = usb_stor_control_msg(us, us->send_ctrl_pipe,
				      USB_REQ_SET_FEATURE,
				      USB_TYPE_STANDARD | USB_RECIP_DEVICE,
				      0x01, 0x0, NULL, 0x0, 1 * HZ);
	usb_stor_dbg(us, "Huawei mode set result is %d\n", result);
	return 0;
}

/*
 * Realtek Wi-Fi dongles (RTL8188GU, RTL8821CU, ...) first show up as a CD-ROM
 * with Windows drivers (0bda:1a2b). Eject that disc, as usb_modeswitch's
 * StandardEject does, so the dongle re-enumerates in Wi-Fi mode. Android has
 * no usb_modeswitch, so do it here.
 */
static int usb_stor_send_cdb(struct us_data *us, u32 tag, const u8 *cdb,
			     u8 len)
{
	struct bulk_cb_wrap *bcb;
	struct bulk_cs_wrap *bcs;
	int partial;
	int res;

	/*
	 * usb_bulk_msg() maps the buffer itself, so do not hand it the
	 * coherent us->iobuf.
	 */
	bcb = kzalloc(max(US_BULK_CB_WRAP_LEN, US_BULK_CS_WRAP_LEN), GFP_NOIO);
	if (!bcb)
		return -ENOMEM;
	bcs = (struct bulk_cs_wrap *) bcb;

	bcb->Signature = cpu_to_le32(US_BULK_CB_SIGN);
	bcb->Tag = cpu_to_le32(tag);
	bcb->DataTransferLength = cpu_to_le32(0);
	bcb->Flags = bcb->Lun = 0;
	bcb->Length = len;
	memcpy(bcb->CDB, cdb, len);

	/* Bounded waits: a dongle that switches may never answer. */
	res = usb_bulk_msg(us->pusb_dev, us->send_bulk_pipe, bcb,
			   US_BULK_CB_WRAP_LEN, &partial, 3000);
	if (res)
		goto out;

	/*
	 * Read the status like usb_modeswitch does: some dongles only act on
	 * the command once the host has collected it.
	 */
	res = usb_bulk_msg(us->pusb_dev, us->recv_bulk_pipe, bcs,
			   US_BULK_CS_WRAP_LEN, &partial, 3000);
	if (!res)
		res = bcs->Status;
out:
	kfree(bcb);
	return res;
}

int usb_stor_realtek_cd_eject_init(struct us_data *us)
{
	/* PREVENT ALLOW MEDIUM REMOVAL: allow */
	static const u8 allow_removal[6] = { 0x1e, 0, 0, 0, 0, 0 };
	/* START STOP UNIT: LoEj=1, Start=0 */
	static const u8 eject[6] = { 0x1b, 0, 0, 0, 0x02, 0 };
	int res;

	res = usb_stor_send_cdb(us, 0x12345678, allow_removal,
				sizeof(allow_removal));
	dev_info(&us->pusb_intf->dev,
		 "Realtek driver CD: allow medium removal: %d\n", res);

	/* The dongle may drop off the bus before it sends a status. */
	res = usb_stor_send_cdb(us, 0x12345679, eject, sizeof(eject));
	dev_info(&us->pusb_intf->dev,
		 "Realtek driver CD: eject to switch to Wi-Fi mode: %d\n", res);

	/* Do not bind: the device comes back with its Wi-Fi USB ID. */
	return -ENODEV;
}
