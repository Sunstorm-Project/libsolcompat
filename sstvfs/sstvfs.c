#include <sys/types.h>
#include <sys/param.h>
#include <sys/conf.h>
#include <sys/file.h>
#include <sys/open.h>
#include <sys/stat.h>
#include <sys/modctl.h>
#include <sys/errno.h>
#include <sys/ddi.h>
#include <sys/sunddi.h>
#include <sys/uio.h>
static dev_info_t *instance;
#include <sys/thread.h>
#include <sys/vfs.h>
#include <sys/vnode.h>
#include <sys/pathname.h>
#include "sstvfs.h"

static int
sst_open(dev_t *dev, int flags, int type, cred_t *cr)
{
    if (type != OTYP_CHR || getminor(*dev)) return ENXIO;
    if (flags & FWRITE) return EACCES;
    return 0;
}

extern struct vnodeops ufs_vnodeops;
char _depends_on[] = "fs/ufs";

/* The UFS VOP_OPEN used by fassign does not substitute a device vnode.
 * On success the descriptor owns the lookup reference. */
static int
sst_open_file(char *path, int options, cred_t *cr, int *rval)
{
    vnode_t *vp = NULL;
    vattr_t attr = {0};
    int err, mode = FREAD, access = VREAD;
    if (options & SSTVFS_WRITE) { mode = FWRITE; access = VWRITE; }
    if (options & SSTVFS_RDWR) { mode = FREAD | FWRITE; access = VREAD | VWRITE; }
    if (options & SSTVFS_APPEND) mode |= FAPPEND;
    if (options & SSTVFS_NONBLOCK) mode |= FNONBLOCK;
    if (options & SSTVFS_LARGE) mode |= FOFFMAX;
    err = lookupname(path, UIO_USERSPACE, NO_FOLLOW, NULL, &vp);
    if (err) return err;
    if (vp->v_type == VLNK) err = ELOOP;
    else if (vp->v_op != &ufs_vnodeops) err = ENOTSUP;
    else if ((options & SSTVFS_DIRECTORY) && vp->v_type != VDIR) err = ENOTDIR;
    else if (vp->v_type != VREG && vp->v_type != VDIR) err = ENOTSUP;
    else if ((mode & FWRITE) && vp->v_type == VDIR) err = EISDIR;
    else if ((mode & FWRITE) && (vp->v_vfsp->vfs_flag & VFS_RDONLY)) err = EROFS;
    else if (IS_SWAPVP(vp)) err = ENOTSUP;
    else err = VOP_ACCESS(vp, access, 0, cr);
    if (!err && vp->v_type == VREG) {
        attr.va_mask = AT_SIZE | AT_MODE;
        err = VOP_GETATTR(vp, &attr, 0, cr);
        if (!err && MANDLOCK(vp, attr.va_mode)) err = ENOTSUP;
        if (!err && !(options & SSTVFS_LARGE) && attr.va_size > 0x7fffffffUL)
            err = EOVERFLOW;
    }
    if (!err)
        err = fassign(&vp, mode, rval);
    if (err) VN_RELE(vp);
    return err;
}

static int
sst_link(intptr_t arg, int mode, cred_t *cr, enum symfollow follow)
{
    struct sstvfs_pair names;
    struct pathname dest;
    vnode_t *src = NULL, *parent = NULL;
    int err;
    if (ddi_copyin((void *)arg, &names, sizeof names, mode)) return EFAULT;
    err = pn_get((char *)names.to, UIO_USERSPACE, &dest);
    if (err) return err;
    err = lookupname((char *)names.from, UIO_USERSPACE, follow, NULL, &src);
    if (err) { pn_free(&dest); return err; }
    err = lookuppn(&dest, NULL, NO_FOLLOW, &parent, NULL);
    if (!err) {
        if (src->v_op != &ufs_vnodeops || parent->v_op != &ufs_vnodeops)
            err = ENOTSUP;
        else if (src->v_type != VLNK && src->v_type != VREG) err = ENOTSUP;
        else if (parent->v_type != VDIR) err = ENOTDIR;
        else if (src->v_vfsp != parent->v_vfsp) err = EXDEV;
        else if (parent->v_vfsp->vfs_flag & VFS_RDONLY) err = EROFS;
        else if (!(err = VOP_ACCESS(parent, VWRITE | VEXEC, 0, cr)))
            err = VOP_LINK(parent, src, dest.pn_path, cr);
        VN_RELE(parent);
    }
    VN_RELE(src);
    pn_free(&dest);
    return err;
}

static int
sst_ioctl(dev_t dev, int cmd, intptr_t arg, int mode, cred_t *cr, int *rval)
{
    vnode_t *vp = NULL;
    int err;
    if (getminor(dev)) return ENXIO;
    cr = CRED();
    if (cmd == SSTVFS_ABI) { *rval = 3; return 0; }
    if (cmd == SSTVFS_LINKAT) return sst_link(arg, mode, cr, NO_FOLLOW);
    if (cmd == SSTVFS_LINK_FOLLOW) return sst_link(arg, mode, cr, FOLLOW);
    if ((cmd & ~63) == SSTVFS_OPEN)
        return sst_open_file((char *)arg, cmd & 63, cr, rval);
    if (cmd != SSTVFS_TYPE) return ENOTTY;
    /* Diagnostic only. Never authorize a later pathname open from this result. */
    err = lookupname((char *)arg, UIO_USERSPACE, NO_FOLLOW, NULL, &vp);
    if (err) return err;
    switch (vp->v_type) {
    case VREG: *rval = SSTVFS_FILE; break;
    case VDIR: *rval = SSTVFS_DIR; break;
    case VLNK: *rval = SSTVFS_LINK; break;
    default: err = ENOTSUP; break;
    }
    VN_RELE(vp);
    return err;
}

static int
sst_attach(dev_info_t *dip, ddi_attach_cmd_t cmd)
{
    if (cmd != DDI_ATTACH || ddi_get_instance(dip)) return DDI_FAILURE;
    instance = dip;
    if (ddi_create_minor_node(dip, "ctl", S_IFCHR, 0, DDI_PSEUDO, 0) != DDI_SUCCESS) {
        ddi_remove_minor_node(dip, NULL);
        instance = NULL;
        return DDI_FAILURE;
    }
    return DDI_SUCCESS;
}

static int
sst_detach(dev_info_t *dip, ddi_detach_cmd_t cmd)
{
    if (cmd != DDI_DETACH) return DDI_FAILURE;
    ddi_remove_minor_node(dip, NULL);
    instance = NULL;
    return DDI_SUCCESS;
}
static int
sst_info(dev_info_t *dip, ddi_info_cmd_t cmd, void *arg, void **result)
{
    if (cmd == DDI_INFO_DEVT2INSTANCE)
        *result = NULL;
    else if (cmd == DDI_INFO_DEVT2DEVINFO && instance)
        *result = instance;
    else
        return DDI_FAILURE;
    return DDI_SUCCESS;
}

static struct cb_ops callbacks = {
    sst_open, nulldev, nodev, nodev, nodev, nodev, nodev, sst_ioctl,
    nodev, nodev, nodev, nochpoll, ddi_prop_op, NULL, D_NEW | D_MP
};
static struct dev_ops ops = {
    DEVO_REV, 0, sst_info, nulldev, nulldev, sst_attach, sst_detach,
    nodev, &callbacks, NULL, NULL
};
static struct modldrv driver = {
    &mod_driverops, "Sunstorm VFS probe", &ops
};
static struct modlinkage linkage = { MODREV_1, { &driver, NULL } };

int _init(void) { return mod_install(&linkage); }
int _fini(void) { return mod_remove(&linkage); }
int _info(struct modinfo *info) { return mod_info(&linkage, info); }
