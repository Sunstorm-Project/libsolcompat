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
#include <sys/mutex.h>
#include "solrandom.h"

static dev_info_t *instance;
static kmutex_t lock;
static rng_byte key[32];
static int ready;
/* Solaris calls close on the final character-device close per minor. */
static int readers;

static int
rng_open(dev_t *dev, int flags, int type, cred_t *cr)
{
    int error;
    if (type != OTYP_CHR)
        return ENXIO;
    switch (getminor(*dev)) {
    case 0:
        if (flags & FWRITE)
            return EACCES;
        mutex_enter(&lock);
        error = ready ? 0 : EAGAIN;
        if (!error)
            readers = 1;
        mutex_exit(&lock);
        return error;
    case 1:
        return (flags & FREAD) ? EACCES : drv_priv(cr);
    default:
        return ENXIO;
    }
}

static int
rng_close(dev_t dev, int flags, int type, cred_t *cr)
{
    if (getminor(dev) == 0) {
        mutex_enter(&lock);
        readers = 0;
        mutex_exit(&lock);
    }
    return 0;
}

static int
rng_ioctl(dev_t dev, int cmd, intptr_t arg, int mode, cred_t *cr, int *rval)
{
    if (getminor(dev) != 1 || cmd != SOLRANDOM_STOP)
        return ENOTTY;
    if (drv_priv(cr))
        return EPERM;
    mutex_enter(&lock);
    if (readers) {
        mutex_exit(&lock);
        return EBUSY;
    }
    ready = 0;
    rng_wipe(key, sizeof key);
    mutex_exit(&lock);
    *rval = 0;
    return 0;
}

static int
rng_write(dev_t dev, struct uio *uio, cred_t *cr)
{
    rng_byte seed[32], discard[32];
    unsigned i;
    int error;
    if (getminor(dev) != 1 || drv_priv(cr))
        return EPERM;
    if (uio->uio_resid != sizeof seed)
        return EINVAL;
    error = uiomove((caddr_t)seed, sizeof seed, UIO_WRITE, uio);
    if (!error) {
        mutex_enter(&lock);
        for (i = 0; i < sizeof seed; i++)
            key[i] ^= seed[i];
        rng_step(key, discard);
        rng_wipe(discard, sizeof discard);
        ready = 1;
        mutex_exit(&lock);
    }
    rng_wipe(seed, sizeof seed);
    return error;
}

static int
rng_read(dev_t dev, struct uio *uio, cred_t *cr)
{
    rng_byte buf[256];
    int error = 0;
    if (getminor(dev) != 0)
        return ENXIO;
    while (uio->uio_resid > 0) {
        unsigned i, n = uio->uio_resid > 256 ? 256 : uio->uio_resid;
        mutex_enter(&lock);
        if (!ready) {
            mutex_exit(&lock);
            return EAGAIN;
        }
        for (i = 0; i < n; i += 32)
            rng_step(key, buf + i);
        mutex_exit(&lock);
        error = uiomove((caddr_t)buf, n, UIO_READ, uio);
        rng_wipe(buf, sizeof buf);
        if (error)
            break;
    }
    return error;
}

static int
rng_attach(dev_info_t *dip, ddi_attach_cmd_t cmd)
{
    if (cmd != DDI_ATTACH || ddi_get_instance(dip) != 0)
        return DDI_FAILURE;
    mutex_init(&lock, NULL, MUTEX_DRIVER, NULL);
    instance = dip;
    if (ddi_create_minor_node(dip, "urandom", S_IFCHR, 0, DDI_PSEUDO, 0)
        != DDI_SUCCESS ||
        ddi_create_minor_node(dip, "seed", S_IFCHR, 1, DDI_PSEUDO, 0)
        != DDI_SUCCESS) {
        ddi_remove_minor_node(dip, NULL);
        instance = NULL;
        mutex_destroy(&lock);
        return DDI_FAILURE;
    }
    return DDI_SUCCESS;
}

static int
rng_detach(dev_info_t *dip, ddi_detach_cmd_t cmd)
{
    /* Boot and memory pressure can trigger idle unload. State must survive
     * until a privileged administrator explicitly stops the generator. */
    if (cmd != DDI_DETACH || ready)
        return DDI_FAILURE;
    ddi_remove_minor_node(dip, NULL);
    instance = NULL;
    ready = 0;
    rng_wipe(key, sizeof key);
    mutex_destroy(&lock);
    return DDI_SUCCESS;
}

static int
rng_info(dev_info_t *dip, ddi_info_cmd_t cmd, void *arg, void **result)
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
    rng_open, rng_close, nodev, nodev, nodev, rng_read, rng_write, rng_ioctl,
    nodev, nodev, nodev, nochpoll, ddi_prop_op, NULL, D_NEW | D_MP
};
static struct dev_ops ops = {
    DEVO_REV, 0, rng_info, nulldev, nulldev, rng_attach, rng_detach,
    nodev, &callbacks, NULL, NULL
};
static struct modldrv driver = {
    &mod_driverops, "Sunstorm random", &ops
};
static struct modlinkage linkage = { MODREV_1, { &driver, NULL } };

int _init(void) { return mod_install(&linkage); }
int _fini(void) { return mod_remove(&linkage); }
int _info(struct modinfo *info) { return mod_info(&linkage, info); }
